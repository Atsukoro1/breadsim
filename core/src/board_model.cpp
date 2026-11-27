#include "bsim/board_model.hpp"

#include <algorithm>
#include <cmath>
#include <unordered_map>

#include "bsim/simulator.hpp"

namespace bsim {

namespace {

using Rail = Breadboard::Rail;

struct Reach {
  double min, max;
};

// How far apart a part's two end legs can be, in pitches.
Reach reach(PartKind kind) {
  switch (kind) {
    case PartKind::Wire: return {1.0, 1e9};
    case PartKind::Resistor: return {3.0, 12.0};
    case PartKind::Led: return {1.0, 3.0};
    case PartKind::Capacitor: return {2.0, 12.0};
    case PartKind::Switch: return {2.0, 5.0};
    case PartKind::Diode: return {3.0, 8.0};
    case PartKind::Transistor: return {2.0, 2.0};
    case PartKind::Potentiometer: return {2.0, 2.0};
  }
  return {1.0, 1e9};
}

}  // namespace

struct BoardModel::Live {
  struct Entry {
    Component* main = nullptr;  // the part itself; for a potentiometer, the a-to-wiper half
    Component* aux = nullptr;   // potentiometer: the wiper-to-b half
    NodeId a = kGround, mid = kGround, b = kGround;
    std::string pinout;         // transistors: which terminal each leg is
    bool fet = false;
    bool pChannel = false;
  };
  Circuit circuit;
  Simulator sim{circuit};
  VoltageSource* battery = nullptr;
  std::unordered_map<int, Entry> byId;
};

BoardModel::BoardModel(int rows) : rows_(rows) {}
BoardModel::~BoardModel() = default;

double BoardModel::z(const HoleRef& h) {
  if (h.onRail) {
    static const double railZ[] = {-9.0, -8.0, 8.0, 9.0};
    return railZ[static_cast<int>(h.rail)];
  }
  const int c = h.column - 'a';
  return c < 5 ? -5.5 + c : 1.5 + (c - 5);
}

double BoardModel::span(const HoleRef& a, const HoleRef& b) {
  return std::hypot(x(a) - x(b), z(a) - z(b));
}

std::optional<HoleRef> BoardModel::holeNear(double px, double pz) const {
  const int row = int(std::lround(px));
  if (std::fabs(px - row) > 0.5) return std::nullopt;
  std::optional<HoleRef> best;
  double bestDistance = 0.5;
  auto consider = [&](const HoleRef& h) {
    const double d = std::fabs(pz - z(h));
    if (d < bestDistance && exists(h)) {
      bestDistance = d;
      best = h;
    }
  };
  for (char col = 'a'; col <= 'j'; ++col) consider(HoleRef::strip(col, row));
  for (Rail r : {Rail::TopPlus, Rail::TopMinus, Rail::BottomPlus, Rail::BottomMinus}) consider(HoleRef::power(r, row));
  return best;
}

bool BoardModel::exists(const HoleRef& h) const {
  if (h.row < 1 || h.row > rows_) return false;
  // Rails have a gap after every fifth hole, like the real thing.
  return h.onRail ? h.row % 6 != 0 : (h.column >= 'a' && h.column <= 'j');
}

bool BoardModel::isFree(const HoleRef& h, int ignoreId) const {
  if (h == batteryPlus() || h == batteryMinus()) return false;
  return std::none_of(parts_.begin(), parts_.end(), [&](const Part& p) {
    return p.id != ignoreId && (p.a == h || p.b == h || (threeLegged(p.kind) && p.mid == h));
  });
}

std::optional<HoleRef> BoardModel::middle(const HoleRef& a, const HoleRef& b) const {
  const auto m = holeNear((x(a) + x(b)) / 2.0, (z(a) + z(b)) / 2.0);
  // The three legs must be evenly spaced in a straight line.
  if (!m || std::fabs(span(a, *m) - 1.0) > 1e-6 || std::fabs(span(*m, b) - 1.0) > 1e-6) return std::nullopt;
  return m;
}

bool BoardModel::fits(PartKind kind, const HoleRef& a, const HoleRef& b, int ignoreId) const {
  if (!exists(a) || !exists(b) || a == b || !isFree(a, ignoreId) || !isFree(b, ignoreId)) return false;
  const Reach r = reach(kind);
  const double d = span(a, b);
  if (d < r.min - 1e-9 || d > r.max + 1e-9) return false;
  if (threeLegged(kind)) {
    const auto m = middle(a, b);
    if (!m || !isFree(*m, ignoreId)) return false;
  }
  return true;
}

bool BoardModel::canMove(int id, const HoleRef& a, const HoleRef& b) const {
  const Part* p = find(id);
  return p && fits(p->kind, a, b, id);
}

int BoardModel::add(PartKind kind, const std::string& model, const HoleRef& a, const HoleRef& b, double value) {
  if (!fits(kind, a, b, -1)) return -1;
  Part p;
  p.id = nextId_++;
  p.kind = kind;
  p.model = model;
  p.a = a;
  p.b = b;
  if (threeLegged(kind)) p.mid = *middle(a, b);
  p.value = value;
  parts_.push_back(p);
  dirty_ = true;
  return p.id;
}

int BoardModel::place(PartKind kind, const HoleRef& a, const HoleRef& b) {
  if (kind == PartKind::Wire) return add(kind, "", a, b, 0.0);
  const CatalogEntry& e = catalog_.defaultFor(kind);
  return add(kind, e.name, a, b, e.value);
}

int BoardModel::place(PartKind kind, const HoleRef& a, const HoleRef& b, double value) {
  return add(kind, kind == PartKind::Wire ? "" : catalog_.defaultFor(kind).name, a, b, value);
}

int BoardModel::place(const std::string& model, const HoleRef& a, const HoleRef& b) {
  const CatalogEntry* e = catalog_.find(model);
  return e ? add(e->kind, e->name, a, b, e->value) : -1;
}

bool BoardModel::move(int id, const HoleRef& a, const HoleRef& b) {
  if (!canMove(id, a, b)) return false;
  Part* p = findMutable(id);
  p->a = a;
  p->b = b;
  if (threeLegged(p->kind)) p->mid = *middle(a, b);
  dirty_ = true;
  return true;
}

bool BoardModel::remove(int id) {
  const auto it = std::find_if(parts_.begin(), parts_.end(), [&](const Part& p) { return p.id == id; });
  if (it == parts_.end()) return false;
  parts_.erase(it);
  dirty_ = true;
  return true;
}

void BoardModel::clear() {
  parts_.clear();
  dirty_ = true;
}

const Part* BoardModel::find(int id) const {
  for (const Part& p : parts_)
    if (p.id == id) return &p;
  return nullptr;
}

Part* BoardModel::findMutable(int id) { return const_cast<Part*>(find(id)); }

const CatalogEntry* BoardModel::entryOf(const Part& p) const {
  if (p.kind == PartKind::Wire) return nullptr;
  const CatalogEntry* e = catalog_.find(p.model);
  return e ? e : &catalog_.defaultFor(p.kind);
}

void BoardModel::setClosed(int id, bool closed) {
  Part* p = findMutable(id);
  if (!p || p->kind != PartKind::Switch) return;
  p->closed = closed;
  if (!live_) return;
  if (const auto it = live_->byId.find(id); it != live_->byId.end() && it->second.main)
    static_cast<Switch*>(it->second.main)->closed = closed;
}

void BoardModel::setValue(int id, double value) {
  Part* p = findMutable(id);
  if (!p || value <= 0.0) return;
  if (p->kind == PartKind::Potentiometer) {
    p->value = value;
    setPosition(id, p->position);
    return;
  }
  if (p->kind != PartKind::Resistor && p->kind != PartKind::Capacitor) return;
  p->value = value;
  if (!live_) return;
  const auto it = live_->byId.find(id);
  if (it == live_->byId.end() || !it->second.main) return;
  if (p->kind == PartKind::Resistor)
    static_cast<Resistor*>(it->second.main)->ohms = value;
  else
    static_cast<Capacitor*>(it->second.main)->farads = value;
}

void BoardModel::setPosition(int id, double position) {
  Part* p = findMutable(id);
  if (!p || p->kind != PartKind::Potentiometer) return;
  p->position = std::clamp(position, 0.0, 1.0);
  if (!live_) return;
  const auto it = live_->byId.find(id);
  if (it == live_->byId.end() || !it->second.main) return;
  static_cast<Resistor*>(it->second.main)->ohms = std::max(1.0, p->value * p->position);
  static_cast<Resistor*>(it->second.aux)->ohms = std::max(1.0, p->value * (1.0 - p->position));
}

void BoardModel::rebuild() {
  const std::unique_ptr<Live> old = std::move(live_);
  live_ = std::make_unique<Live>();
  dirty_ = false;

  // Each strip and rail is a site. Wires are real (tiny) resistances rather
  // than joins, so the current through each one is known.
  Connectivity conn;
  const Breadboard board(conn, rows_);
  auto site = [&](const HoleRef& h) { return h.onRail ? board.rail(h.rail) : board.hole(h.column, h.row); };
  conn.setGround(site(batteryMinus()));
  conn.resolve();

  // Only strips with a leg in them become solver nodes.
  std::unordered_map<NodeId, NodeId> compact{{kGround, kGround}};
  auto node = [&](const HoleRef& h) {
    return compact.try_emplace(conn.node(site(h)), NodeId(compact.size())).first->second;
  };
  const NodeId plus = node(batteryPlus());
  for (const Part& p : parts_) {
    Live::Entry& e = live_->byId[p.id];
    e.a = node(p.a);
    e.b = node(p.b);
    if (threeLegged(p.kind)) e.mid = node(p.mid);
  }
  NodeId next = NodeId(compact.size());  // nodes inside parts come after the strips

  Circuit& c = live_->circuit;
  live_->sim.options.gmin = 1e-9;  // about the leakage of a real board; keeps loose strips well-behaved
  live_->sim.options.maxIterations = 40;  // give up early and let stepBy() shorten the step instead
  const NodeId cell = next++;      // between the ideal cell and its internal resistance
  live_->battery = &c.add<VoltageSource>(cell, kGround, kBatteryVolts);
  c.add<Resistor>(cell, plus, kBatteryOhms);

  for (const Part& p : parts_) {
    Live::Entry& e = live_->byId[p.id];
    const CatalogEntry* entry = entryOf(p);
    switch (p.kind) {
      case PartKind::Wire: e.main = &c.add<Switch>(e.a, e.b, true); break;
      case PartKind::Resistor: e.main = &c.add<Resistor>(e.a, e.b, p.value); break;
      case PartKind::Switch: e.main = &c.add<Switch>(e.a, e.b, p.closed); break;
      case PartKind::Led:
      case PartKind::Diode: {
        if (p.burnt) break;
        NodeId anode = e.a;
        if (entry->diode.rs > 0.0) {
          anode = next++;
          c.add<Resistor>(e.a, anode, entry->diode.rs);
        }
        e.main = &c.add<Diode>(anode, e.b, entry->diode);
        if (entry->zenerVolts > 0.0) {
          // Reverse breakdown: a second diode from cathode to a point held
          // zenerVolts above the anode.
          const NodeId held = next++;
          c.add<VoltageSource>(held, e.a, entry->zenerVolts);
          NodeId from = e.b;
          if (entry->zener.rs > 0.0) {
            from = next++;
            c.add<Resistor>(e.b, from, entry->zener.rs);
          }
          e.aux = &c.add<Diode>(from, held, entry->zener);
        }
        break;
      }
      case PartKind::Capacitor: {
        double v0 = 0.0;
        if (old)
          if (const auto it = old->byId.find(p.id); it != old->byId.end() && it->second.main)
            v0 = static_cast<Capacitor*>(it->second.main)->storedVoltage();
        e.main = &c.add<Capacitor>(e.a, e.b, p.value, v0);
        break;
      }
      case PartKind::Transistor: {
        e.pinout = entry->pinout;
        const NodeId legs[3] = {e.a, e.mid, e.b};
        NodeId collector = e.b, base = e.mid, emitter = e.a;
        for (int i = 0; i < 3 && i < int(e.pinout.size()); ++i) {
          if (e.pinout[i] == 'C') collector = legs[i];
          if (e.pinout[i] == 'B') base = legs[i];
          if (e.pinout[i] == 'E') emitter = legs[i];
        }
        if (entry->device == CatalogEntry::Device::Bjt) {
          e.main = &c.add<Bjt>(collector, base, emitter, entry->bjt);
          break;
        }
        // Field-effect transistor: legs are D, G, S.
        e.fet = true;
        e.pChannel = entry->fet.pChannel;
        NodeId drain = e.b, gate = e.mid, source = e.a;
        for (int i = 0; i < 3 && i < int(e.pinout.size()); ++i) {
          if (e.pinout[i] == 'D') drain = legs[i];
          if (e.pinout[i] == 'G') gate = legs[i];
          if (e.pinout[i] == 'S') source = legs[i];
        }
        const NodeId drainPin = drain, sourcePin = source;
        if (entry->fet.rd > 1e-4) {
          drain = next++;
          c.add<Resistor>(drainPin, drain, entry->fet.rd);
        }
        if (entry->fet.rs > 1e-4) {
          source = next++;
          c.add<Resistor>(sourcePin, source, entry->fet.rs);
        }
        e.main = &c.add<Fet>(drain, gate, source, entry->fet);
        const DiodeModel junction{entry->fet.is, entry->fet.n, 0.0};
        const bool p = entry->fet.pChannel;
        if (entry->fet.jfet) {
          // Gate junctions: forward-biasing the gate makes it conduct.
          c.add<Diode>(p ? source : gate, p ? gate : source, junction);
          c.add<Diode>(p ? drain : gate, p ? gate : drain, junction);
        } else {
          // Body diode, from source to drain in an n-channel part.
          e.aux = &c.add<Diode>(p ? drainPin : sourcePin, p ? sourcePin : drainPin, junction);
        }
        break;
      }
      case PartKind::Potentiometer:
        e.main = &c.add<Resistor>(e.a, e.mid, std::max(1.0, p.value * p.position));
        e.aux = &c.add<Resistor>(e.mid, e.b, std::max(1.0, p.value * (1.0 - p.position)));
        break;
    }
  }
  c.setNodeCount(next);
}

// Advances by dt, splitting the step in two (repeatedly) wherever the solver
// cannot follow it in one go. Fast switching edges get tiny steps; the rest of
// the time one step is enough.
bool BoardModel::stepBy(double dt, int depth) {
  if (live_->sim.step(dt)) return true;
  if (depth >= 22) return false;
  const bool first = stepBy(dt / 2.0, depth + 1);
  return stepBy(dt / 2.0, depth + 1) && first;
}

void BoardModel::advance(double dt, int steps) {
  if (dirty_) rebuild();
  for (int i = 0; i < steps; ++i)
    if (!stepBy(dt, 0)) ++failedSteps_;
  time_ += dt * steps;

  for (Part& p : parts_) {
    if ((p.kind != PartKind::Led && p.kind != PartKind::Diode) || p.burnt) continue;
    const double limit = entryOf(p)->maxCurrent;
    if (limit > 0.0 && std::fabs(current(p.id)) > limit) {
      p.burnt = true;
      dirty_ = true;
    }
  }
}

double BoardModel::current(int id) const {
  if (!live_) return 0.0;
  const auto it = live_->byId.find(id);
  if (it == live_->byId.end() || !it->second.main) return 0.0;
  const Solution& s = live_->sim.solution();
  const Part* p = find(id);
  // A diode in breakdown carries current backwards through its second junction.
  if (p && (p->kind == PartKind::Diode || p->kind == PartKind::Led) && it->second.aux)
    return it->second.main->current(s) - it->second.aux->current(s);
  return it->second.main->current(s);
}

double BoardModel::voltage(int id) const {
  const auto v = legVoltages(id);
  return v[0] - v[2];
}

std::array<double, 3> BoardModel::legVoltages(int id) const {
  if (!live_) return {0.0, 0.0, 0.0};
  const auto it = live_->byId.find(id);
  if (it == live_->byId.end()) return {0.0, 0.0, 0.0};
  const Solution& s = live_->sim.solution();
  return {s.v(it->second.a), s.v(it->second.mid), s.v(it->second.b)};
}

std::array<double, 3> BoardModel::legCurrents(int id) const {
  if (!live_) return {0.0, 0.0, 0.0};
  const auto it = live_->byId.find(id);
  if (it == live_->byId.end() || !it->second.main) return {0.0, 0.0, 0.0};
  const Live::Entry& e = it->second;
  const Solution& s = live_->sim.solution();
  const Part* p = find(id);
  if (p && p->kind == PartKind::Transistor && e.fet) {
    // Drain current through the channel, plus whatever the body diode carries backwards.
    double drain = static_cast<const Fet*>(e.main)->drainCurrent(s);
    if (e.aux) drain += (e.pChannel ? 1.0 : -1.0) * e.aux->current(s);
    std::array<double, 3> legs{0.0, 0.0, 0.0};
    for (int i = 0; i < 3 && i < int(e.pinout.size()); ++i)
      legs[i] = e.pinout[i] == 'D' ? drain : e.pinout[i] == 'S' ? -drain : 0.0;
    return legs;
  }
  if (p && p->kind == PartKind::Transistor) {
    const Bjt* q = static_cast<const Bjt*>(e.main);
    const double ic = q->collectorCurrent(s), ib = q->baseCurrent(s);
    std::array<double, 3> legs{0.0, 0.0, 0.0};
    for (int i = 0; i < 3 && i < int(e.pinout.size()); ++i)
      legs[i] = e.pinout[i] == 'C' ? ic : e.pinout[i] == 'B' ? ib : -(ic + ib);
    return legs;
  }
  if (p && p->kind == PartKind::Potentiometer) {
    const double first = e.main->current(s), second = e.aux->current(s);
    return {first, second - first, -second};
  }
  const double i = current(id);
  return {i, 0.0, -i};
}

double BoardModel::batteryCurrent() const {
  return live_ ? -live_->battery->current(live_->sim.solution()) : 0.0;
}

}  // namespace bsim
