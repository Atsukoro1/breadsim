#include "bsim/board/board_circuit.hpp"

#include <algorithm>
#include <cstdio>

namespace bsim {

namespace {
constexpr int kMaxHalvings = 22;        // a 100 us step can shrink to about 0.02 ns
constexpr double kBoardLeakage = 1e-9;  // siemens to ground at every strip, about what a real board leaks
double halfOf(double value, double fraction) { return std::max(1.0, value * fraction); }  // a pot half is never 0 ohm
}  // namespace

BoardCircuit::BoardCircuit(const std::vector<Part>& parts, const Catalog& catalog, const BoardGeometry& geometry,
                           const Battery& battery, BoardCircuit* previous) {
  // Each strip and rail is a site. Wires are real (tiny) resistances rather
  // than joins, so the current through each one is known.
  Connectivity conn;
  const Breadboard board(conn, geometry.rows());
  auto site = [&](const HoleRef& h) { return h.onRail ? board.rail(h.rail) : board.hole(h.column, h.row); };
  conn.setGround(site(battery.minus));
  conn.resolve();

  // Only strips with a leg in them become solver nodes.
  std::unordered_map<NodeId, NodeId> compact{{kGround, kGround}};
  auto node = [&](const HoleRef& h) {
    return compact.try_emplace(conn.node(site(h)), NodeId(compact.size())).first->second;
  };
  const NodeId plus = node(battery.plus);
  for (const Part& p : parts) {
    Wiring& w = wiring_[p.id];
    for (const HoleRef& pin : p.pins) w.pins.push_back(node(pin));
    w.a = node(p.a);
    w.b = node(p.b);
    if (p.pins.size() > 2) w.mid = node(p.mid);
  }
  nextNode_ = NodeId(compact.size());  // nodes inside parts come after the strips
  // Remember which strip is which node, for probes.
  auto remember = [&](const HoleRef& h) {
    const auto found = compact.find(conn.node(site(h)));
    if (found != compact.end()) stripNodes_[stripKey(h)] = found->second;
  };
  for (int row = 1; row <= geometry.rows(); ++row) {
    remember(HoleRef::strip('a', row));
    remember(HoleRef::strip('f', row));
  }
  for (Breadboard::Rail rail : {Breadboard::Rail::TopPlus, Breadboard::Rail::TopMinus, Breadboard::Rail::BottomPlus, Breadboard::Rail::BottomMinus})
    remember(HoleRef::power(rail, 1));

  sim_.options.gmin = kBoardLeakage;
  sim_.options.maxIterations = 40;  // give up early and let step() shorten the step instead
  addBattery(plus);

  for (const Part& p : parts) {
    Wiring& w = wiring_[p.id];
    const CatalogEntry* entry = entryOf(catalog, p);
    const Wiring* old = previous ? previous->wiringOf(p.id) : nullptr;
    if (entry && entry->isModule()) {
      addModule(p, *entry, w);
      if (w.chip && old && old->chip) w.chip->inherit(*old->chip);
      if (w.chip) {
        w.chip->setKnob(p.position);
        w.chip->setContact(p.closed);
      }
      continue;
    }
    switch (p.kind) {
      case PartKind::Wire: w.main = &circuit_.add<Switch>(w.a, w.b, true); break;
      case PartKind::Resistor: w.main = &circuit_.add<Resistor>(w.a, w.b, p.value); break;
      case PartKind::Switch: w.main = &circuit_.add<Switch>(w.a, w.b, p.closed); break;
      case PartKind::Capacitor: {
        const double charge = old && old->main ? static_cast<const Capacitor*>(old->main)->storedVoltage() : 0.0;
        w.main = &circuit_.add<Capacitor>(w.a, w.b, p.value, charge);
        break;
      }
      case PartKind::Led:
      case PartKind::Diode:
        if (!p.burnt) addDiode(*entry, w);
        break;
      case PartKind::Transistor:
        w.pinout = p.pinout.empty() ? entry->pinout : p.pinout;
        if (entry->isFet()) addFet(*entry, w);
        else addBjt(*entry, w);
        break;
      case PartKind::Potentiometer: addPotentiometer(p, w); break;
      case PartKind::RgbLed: addRgbLed(catalog, *entry, w); break;
      case PartKind::Chip: {
        addChip(p, *entry, w);
        if (w.chip && old && old->chip) w.chip->inherit(*old->chip);  // an edit elsewhere must not reset a counter
        break;
      }
      case PartKind::Sounder:
      case PartKind::Motor: w.main = &circuit_.add<Resistor>(w.a, w.b, entry->value); break;
      case PartKind::Sensor:
        w.main = &circuit_.add<Resistor>(w.a, w.b, entry->sensorOhms(p.position));
        w.sensor = entry->sensor;
        break;
    }
  }
  circuit_.setNodeCount(nextNode_);
}

// ---- building ---------------------------------------------------------------

void BoardCircuit::addBattery(NodeId plus) {
  const NodeId cell = newNode();  // between the ideal cell and its internal resistance
  battery_ = &circuit_.add<VoltageSource>(cell, kGround, Battery::kVolts);
  circuit_.add<Resistor>(cell, plus, Battery::kOhms);
}

void BoardCircuit::addDiode(const CatalogEntry& entry, Wiring& w) {
  NodeId anode = w.a;
  if (entry.diode.rs > 0.0) {
    anode = newNode();
    circuit_.add<Resistor>(w.a, anode, entry.diode.rs);
  }
  w.main = &circuit_.add<Diode>(anode, w.b, entry.diode);

  if (entry.zenerVolts <= 0.0) return;
  // Reverse breakdown: a second diode from the cathode to a point held
  // zenerVolts above the anode.
  const NodeId held = newNode();
  circuit_.add<VoltageSource>(held, w.a, entry.zenerVolts);
  NodeId from = w.b;
  if (entry.zener.rs > 0.0) {
    from = newNode();
    circuit_.add<Resistor>(w.b, from, entry.zener.rs);
  }
  w.aux = &circuit_.add<Diode>(from, held, entry.zener);
}

NodeId BoardCircuit::legFor(const Wiring& w, char terminal, NodeId fallback) const {
  const NodeId legs[3] = {w.a, w.mid, w.b};
  for (int i = 0; i < 3 && i < int(w.pinout.size()); ++i)
    if (w.pinout[i] == terminal) return legs[i];
  return fallback;
}

void BoardCircuit::addBjt(const CatalogEntry& entry, Wiring& w) {
  w.main = &circuit_.add<Bjt>(legFor(w, 'C', w.b), legFor(w, 'B', w.mid), legFor(w, 'E', w.a), entry.bjt);
}

void BoardCircuit::addFet(const CatalogEntry& entry, Wiring& w) {
  const FetModel& m = entry.fet;
  w.fet = true;
  w.pChannel = m.pChannel;
  const NodeId drainPin = legFor(w, 'D', w.b), gate = legFor(w, 'G', w.mid), sourcePin = legFor(w, 'S', w.a);

  // Series resistances sit between the pins and the device.
  NodeId drain = drainPin, source = sourcePin;
  if (m.rd > 1e-4) {
    drain = newNode();
    circuit_.add<Resistor>(drainPin, drain, m.rd);
  }
  if (m.rs > 1e-4) {
    source = newNode();
    circuit_.add<Resistor>(sourcePin, source, m.rs);
  }
  w.main = &circuit_.add<Fet>(drain, gate, source, m);

  const DiodeModel junction{m.is, m.n, 0.0};
  if (m.jfet) {
    // Gate junctions: forward-biasing the gate makes it conduct.
    circuit_.add<Diode>(m.pChannel ? source : gate, m.pChannel ? gate : source, junction);
    circuit_.add<Diode>(m.pChannel ? drain : gate, m.pChannel ? gate : drain, junction);
  } else {
    // Body diode, from source to drain in an n-channel part.
    w.aux = &circuit_.add<Diode>(m.pChannel ? drainPin : sourcePin, m.pChannel ? sourcePin : drainPin, junction);
  }
}

void BoardCircuit::addPotentiometer(const Part& part, Wiring& w) {
  w.main = &circuit_.add<Resistor>(w.a, w.mid, halfOf(part.value, part.position));
  w.aux = &circuit_.add<Resistor>(w.mid, w.b, halfOf(part.value, 1.0 - part.position));
}

void BoardCircuit::addLight(Wiring& w, NodeId anode, NodeId cathode, const DiodeModel& model) {
  if (model.rs > 0.0) {
    const NodeId inner = newNode();
    circuit_.add<Resistor>(anode, inner, model.rs);
    anode = inner;
  }
  w.lights.push_back(&circuit_.add<Diode>(anode, cathode, model));
}

// Legs R, common, G, B; the common leg is the cathode of all three.
void BoardCircuit::addRgbLed(const Catalog& catalog, const CatalogEntry& entry, Wiring& w) {
  const char* const colours[3] = {"LED_RED", "LED_GREEN", "LED_BLUE"};
  const int anodes[3] = {0, 2, 3};
  for (int i = 0; i < 3; ++i) {
    const CatalogEntry* led = catalog.find(colours[i]);
    addLight(w, w.pins[anodes[i]], w.pins[1], led ? led->diode : entry.diode);
  }
}

void BoardCircuit::addChip(const Part& part, const CatalogEntry& entry, Wiring& w) {
  auto pin = [&](int number) { return w.pins[number - 1]; };
  switch (entry.chip) {
    case ChipType::SevenSegment: {
      // Common cathode: pins 3 and 8 are the same point inside the display.
      circuit_.add<Switch>(pin(3), pin(8), true);
      const int anodes[8] = {7, 6, 4, 2, 1, 9, 10, 5};  // segments a b c d e f g, then the decimal point
      for (int anode : anodes) addLight(w, pin(anode), pin(3), entry.diode);
      break;
    }
    case ChipType::BarGraph:
      for (int i = 1; i <= 10; ++i) addLight(w, pin(i), pin(21 - i), entry.diode);  // anode i, cathode opposite
      break;
    case ChipType::Logic:
      if (entry.chipModel == "l293d")
        for (int ground : {5, 12, 13}) circuit_.add<Switch>(pin(ground), pin(4), true);  // the four ground pins are one
      w.chip = makeChip(circuit_, entry.chipModel, entry.chipSpec, w.pins);
      if (w.chip && entry.legs > 0) w.main = w.chip;  // a module: its own consumption is its current
      break;
    case ChipType::Regulator: {  // legs IN, GND, OUT
      Regulator::Model model;
      model.volts = entry.value > 0.0 ? entry.value : 5.0;
      w.regulator = &circuit_.add<Regulator>(pin(1), pin(3), pin(2), model);
      w.main = const_cast<Regulator*>(w.regulator);
      break;
    }
    case ChipType::OpAmpDual: addOpAmpPair(w); break;
    case ChipType::Relay:  // 1 and 8 the coil, 4 common, 5 normally open, 6 normally closed
      w.relay = &circuit_.add<Relay>(pin(1), pin(8), pin(4), pin(5), pin(6));
      w.main = const_cast<Relay*>(w.relay);
      break;
    case ChipType::Microcontroller: {
      if (entry.chipModel == "nano") {
        addNano(part, w);
        break;
      }
      const bool big = entry.chipModel == "micro28";
      if (big) {
        // The 28-pin part has a second supply pin and a second ground pin, joined inside.
        circuit_.add<Switch>(pin(20), pin(7), true);
        circuit_.add<Switch>(pin(22), pin(8), true);
      }
      w.chip = &circuit_.add<Microcontroller>(big ? Microcontroller::big() : Microcontroller::small(), w.pins, part.code);
      break;
    }
    case ChipType::None: break;
  }
}

// An Arduino Nano: the microcontroller runs from the 5V pin, which the board's regulator feeds from VIN.
// Fed at the 5V pin instead, the regulator stands aside. A second small regulator makes the 3V3 pin.
void BoardCircuit::addNano(const Part& part, Wiring& w) {
  auto pin = [&](int number) { return w.pins[number - 1]; };
  const NodeId vin = pin(30), five = pin(27), three = pin(17), ground = pin(29);
  circuit_.add<Switch>(pin(4), ground, true);  // the two ground pins are one
  Regulator::Model main;
  main.volts = 5.0;
  main.dropout = 1.1;
  main.outputOhms = 0.5;
  main.quiescentOhms = 3000.0;
  circuit_.add<Regulator>(vin, five, ground, main);
  Regulator::Model small;
  small.volts = 3.3;
  small.dropout = 0.3;
  small.outputOhms = 3.0;
  small.quiescentOhms = 0.0;
  circuit_.add<Regulator>(five, three, ground, small);
  w.chip = &circuit_.add<Microcontroller>(Microcontroller::nano(), w.pins, part.code);
}

void BoardCircuit::addModule(const Part& part, const CatalogEntry& entry, Wiring& w) {
  if (entry.chipModel == "spdt") {  // legs A, COM, B: the contact is "closed" when COM is over at B
    w.changeOver = true;
    w.main = &circuit_.add<Switch>(w.pins[0], w.pins[1], !part.closed);
    w.aux = &circuit_.add<Switch>(w.pins[1], w.pins[2], part.closed);
    return;
  }
  w.chip = makeChip(circuit_, entry.chipModel, entry.chipSpec, w.pins);
  w.main = w.chip;
}

// LM358 layout: A is out 1, in- 2, in+ 3; B is out 7, in- 6, in+ 5; 8 supply, 4 ground.
void BoardCircuit::addOpAmpPair(Wiring& w) {
  auto pin = [&](int number) { return w.pins[number - 1]; };
  circuit_.add<OpAmp>(pin(3), pin(2), pin(1), pin(8), pin(4));
  circuit_.add<OpAmp>(pin(5), pin(6), pin(7), pin(8), pin(4));
  w.main = &circuit_.add<Resistor>(pin(8), pin(4), 20e3);  // what the chip itself draws, about half a milliamp
}

// ---- running ----------------------------------------------------------------

bool BoardCircuit::stepBy(double dt, int depth) {
  if (sim_.step(dt)) return true;
  if (depth >= kMaxHalvings) return false;
  const bool first = stepBy(dt / 2.0, depth + 1);
  return stepBy(dt / 2.0, depth + 1) && first;
}

bool BoardCircuit::step(double dt) { return stepBy(dt, 0); }

void BoardCircuit::setSwitch(int id, bool closed) {
  const Wiring* w = wiringOf(id);
  if (!w || !w->main) return;
  if (w->chip) {
    w->chip->setContact(closed);
  } else if (w->changeOver) {
    static_cast<Switch*>(w->main)->closed = !closed;
    static_cast<Switch*>(w->aux)->closed = closed;
  } else {
    static_cast<Switch*>(w->main)->closed = closed;
  }
}

void BoardCircuit::setValue(const Part& part) {
  const Wiring* w = wiringOf(part.id);
  if (!w || !w->main) return;
  switch (part.kind) {
    case PartKind::Resistor: static_cast<Resistor*>(w->main)->ohms = part.value; break;
    case PartKind::Capacitor: static_cast<Capacitor*>(w->main)->farads = part.value; break;
    case PartKind::Potentiometer:
      static_cast<Resistor*>(w->main)->ohms = halfOf(part.value, part.position);
      static_cast<Resistor*>(w->aux)->ohms = halfOf(part.value, 1.0 - part.position);
      break;
    case PartKind::Sensor:
      if (w->chip) {
        w->chip->setKnob(part.position);
      } else if (w->sensor != CatalogEntry::Sensor::None) {
        CatalogEntry law;
        law.sensor = w->sensor;
        static_cast<Resistor*>(w->main)->ohms = law.sensorOhms(part.position);
      }
      break;
    default: break;
  }
}

// ---- readings ---------------------------------------------------------------

const BoardCircuit::Wiring* BoardCircuit::wiringOf(int id) const {
  const auto it = wiring_.find(id);
  return it == wiring_.end() ? nullptr : &it->second;
}

double BoardCircuit::current(const Part& part) const {
  const Wiring* w = wiringOf(part.id);
  if (!w || !w->main) return 0.0;
  const Solution& s = sim_.solution();
  // A diode in breakdown carries current backwards through its second junction.
  const bool diode = part.kind == PartKind::Diode || part.kind == PartKind::Led;
  if (diode && w->aux) return w->main->current(s) - w->aux->current(s);
  if (w->changeOver) return static_cast<const Switch*>(w->aux)->closed ? w->aux->current(s) : w->main->current(s);
  return w->main->current(s);
}

std::array<double, 3> BoardCircuit::legVoltages(int id) const {
  const Wiring* w = wiringOf(id);
  if (!w) return {0.0, 0.0, 0.0};
  const Solution& s = sim_.solution();
  return {s.v(w->a), s.v(w->mid), s.v(w->b)};
}

std::array<double, 3> BoardCircuit::legCurrents(const Part& part) const {
  const Wiring* w = wiringOf(part.id);
  if (!w || !w->main) return {0.0, 0.0, 0.0};
  const Solution& s = sim_.solution();

  if (part.kind == PartKind::RgbLed || part.kind == PartKind::Chip) return {0.0, 0.0, 0.0};  // see lightCurrents()
  if (part.kind == PartKind::Potentiometer) {
    const double first = w->main->current(s), second = w->aux->current(s);
    return {first, second - first, -second};
  }
  if (part.kind != PartKind::Transistor) {
    const double i = current(part);
    return {i, 0.0, -i};
  }

  // Transistors: work out each terminal's current, then hand them to the legs.
  double collectorOrDrain = 0.0, baseOrGate = 0.0;
  if (w->fet) {
    // Channel current, plus whatever the body diode carries backwards.
    collectorOrDrain = static_cast<const Fet*>(w->main)->drainCurrent(s);
    if (w->aux) collectorOrDrain += (w->pChannel ? 1.0 : -1.0) * w->aux->current(s);
  } else {
    const Bjt* q = static_cast<const Bjt*>(w->main);
    collectorOrDrain = q->collectorCurrent(s);
    baseOrGate = q->baseCurrent(s);
  }
  std::array<double, 3> legs{0.0, 0.0, 0.0};
  for (int i = 0; i < 3 && i < int(w->pinout.size()); ++i) {
    const char t = w->pinout[i];
    legs[i] = (t == 'C' || t == 'D') ? collectorOrDrain : (t == 'B' || t == 'G') ? baseOrGate : -(collectorOrDrain + baseOrGate);
  }
  return legs;
}

std::vector<double> BoardCircuit::pinVoltages(int id) const {
  std::vector<double> out;
  if (const Wiring* w = wiringOf(id))
    for (NodeId n : w->pins) out.push_back(sim_.solution().v(n));
  return out;
}

std::vector<double> BoardCircuit::lightCurrents(int id) const {
  std::vector<double> out;
  if (const Wiring* w = wiringOf(id))
    for (const Diode* led : w->lights) out.push_back(led->current(sim_.solution()));
  return out;
}

std::optional<double> BoardCircuit::holeVoltage(const HoleRef& h) const {
  const auto found = stripNodes_.find(stripKey(h));
  if (found == stripNodes_.end()) return std::nullopt;
  return sim_.solution().v(found->second);
}

std::string BoardCircuit::chipState(int id) const {
  const Wiring* w = wiringOf(id);
  if (w && w->relay) return w->relay->energised() ? "pulled in: COM to NO" : "released: COM to NC";
  if (w && w->regulator) {
    char text[48];
    const Regulator::Mode mode = w->regulator->mode();
    if (mode == Regulator::Mode::Off && w->regulator->outputVolts() < 0.05) return "off";
    std::snprintf(text, sizeof text, mode == Regulator::Mode::Regulating ? "regulating: %.2f V out" : mode == Regulator::Mode::Dropout ? "input too low: %.2f V out" : "held from outside: %.2f V", w->regulator->outputVolts());
    return text;
  }
  if (w && w->changeOver) return static_cast<const Switch*>(w->aux)->closed ? "COM to B" : "COM to A";
  return w && w->chip ? w->chip->state() : "";
}

std::vector<std::string> BoardCircuit::chipConsole(int id) const {
  const Wiring* w = wiringOf(id);
  const std::vector<std::string>* lines = w && w->chip ? w->chip->console() : nullptr;
  return lines ? *lines : std::vector<std::string>{};
}

bool BoardCircuit::displayText(int id, Chip::DisplayText& out) const {
  const Wiring* w = wiringOf(id);
  return w && w->chip && w->chip->display(out);
}

double BoardCircuit::batteryCurrent() const { return -battery_->current(sim_.solution()); }

}  // namespace bsim
