#include "bsim/board/board_model.hpp"

#include <algorithm>
#include <cmath>

namespace bsim {

BoardModel::BoardModel(int rows)
    : geometry_(rows),
      battery_{HoleRef::power(Breadboard::Rail::TopPlus, 1), HoleRef::power(Breadboard::Rail::BottomMinus, 1)} {}

BoardModel::~BoardModel() = default;

// ---- placement rules --------------------------------------------------------

bool BoardModel::isFree(const HoleRef& h, int ignoreId) const {
  if (h == battery_.plus || h == battery_.minus) return false;
  return std::none_of(parts_.begin(), parts_.end(), [&](const Part& p) {
    if (p.id == ignoreId) return false;
    if (std::find(p.pins.begin(), p.pins.end(), h) != p.pins.end()) return true;
    const std::vector<HoleRef> under = coveredBy(entryOf(p), p.pins);
    return std::find(under.begin(), under.end(), h) != under.end();
  });
}

// Only parts wider than the gap in the middle cover holes: a display's body reaches
// from its top row of pins to its bottom row, over the columns in between.
std::vector<HoleRef> BoardModel::coveredBy(const CatalogEntry* entry, const std::vector<HoleRef>& pins) const {
  std::vector<HoleRef> under;
  if (!entry || entry->package() != Package::Dip || pins.empty()) return under;
  if (entry->dipTop >= 'e' && entry->dipBottom <= 'f') return under;  // an ordinary chip straddles the gap
  const int rows = int(pins.size()) / 2;
  for (int row = pins.front().row; row < pins.front().row + rows; ++row)
    for (char column = char(entry->dipTop + 1); column < entry->dipBottom; ++column) under.push_back(HoleRef::strip(column, row));
  return under;
}

std::vector<HoleRef> BoardModel::pinsFor(const CatalogEntry* entry, const HoleRef& a, const HoleRef& b) const {
  if (!exists(a) || !exists(b) || a == b) return {};
  const Package package = entry ? entry->package() : Package::TwoLeg;
  if (package == Package::Inline) return geometry_.inlinePins(a, b, entry->pins());
  if (package == Package::Dip) {
    // a is pin 1 in the bottom row; b must be the last pin, straight across.
    if (a.onRail || a.column != entry->dipBottom) return {};
    std::vector<HoleRef> pins = geometry_.dipPins(a, entry->pins(), entry->dipTop);
    if (pins.empty() || !(pins.back() == b)) return {};
    return pins;
  }
  return {a, b};
}

bool BoardModel::fits(const CatalogEntry* entry, PartKind kind, const HoleRef& a, const HoleRef& b, int ignoreId, double value) const {
  const std::vector<HoleRef> pins = pinsFor(entry, a, b);
  if (pins.empty()) return false;
  for (const HoleRef& pin : pins)
    if (!isFree(pin, ignoreId)) return false;
  for (const HoleRef& hole : coveredBy(entry, pins))  // nothing may already be where the body will sit
    for (const Part& p : parts_)
      if (p.id != ignoreId && std::find(p.pins.begin(), p.pins.end(), hole) != p.pins.end()) return false;
  if (pins.size() == 2) {  // legs that bend: they must reach, and not be cramped
    const Reach reach = reachOf(kind);
    const double distance = span(a, b);
    if (distance < reach.min - 1e-9 || distance > reach.max + 1e-9) return false;
  }
  if (allowOverlaps_) return true;
  const std::vector<BodyShape> body = bsim::bodyOf(entry, pins, value);
  if (body.empty()) return true;
  return std::none_of(parts_.begin(), parts_.end(), [&](const Part& p) { return p.id != ignoreId && bodiesOverlap(body, bodyOf(p)); });
}

std::vector<std::pair<int, int>> BoardModel::overlaps() const {
  std::vector<std::pair<int, int>> out;
  std::vector<std::vector<BodyShape>> bodies;
  for (const Part& p : parts_) bodies.push_back(bodyOf(p));
  for (size_t i = 0; i < parts_.size(); ++i)
    for (size_t j = i + 1; j < parts_.size(); ++j)
      if (bodiesOverlap(bodies[i], bodies[j])) out.push_back({parts_[i].id, parts_[j].id});
  return out;
}

bool BoardModel::canPlace(PartKind kind, const HoleRef& a, const HoleRef& b) const {
  const CatalogEntry* e = kind == PartKind::Wire ? nullptr : &catalog_.defaultFor(kind);
  return fits(e, kind, a, b, -1, e ? e->value : 0.0);
}

bool BoardModel::canPlace(const std::string& model, const HoleRef& a, const HoleRef& b) const {
  const CatalogEntry* e = catalog_.find(model);
  return e && fits(e, e->kind, a, b, -1, e->value);
}

std::vector<HoleRef> BoardModel::pinsOf(const std::string& model, const HoleRef& a, const HoleRef& b) const {
  const CatalogEntry* e = catalog_.find(model);
  return e ? pinsFor(e, a, b) : std::vector<HoleRef>{};
}

std::optional<std::pair<HoleRef, HoleRef>> BoardModel::chipEnds(const std::string& model, const HoleRef& clicked) const {
  const CatalogEntry* e = catalog_.find(model);
  if (!e || clicked.onRail) return std::nullopt;
  if (e->package() == Package::Inline && e->pins() >= 4) return std::pair{clicked, HoleRef::strip(clicked.column, clicked.row + e->pins() - 1)};
  if (e->package() != Package::Dip) return std::nullopt;
  return std::pair{HoleRef::strip(e->dipBottom, clicked.row), HoleRef::strip(e->dipTop, clicked.row)};
}

bool BoardModel::canMove(int id, const HoleRef& a, const HoleRef& b) const {
  const Part* p = find(id);
  return p && fits(entryOf(*p), p->kind, a, b, id, p->value);
}

// ---- editing ----------------------------------------------------------------

int BoardModel::add(PartKind kind, const std::string& model, const HoleRef& a, const HoleRef& b, double value) {
  const CatalogEntry* entry = kind == PartKind::Wire ? nullptr : catalog_.find(model);
  if (kind != PartKind::Wire && !entry) return -1;
  if (!fits(entry, kind, a, b, -1, value)) return -1;
  Part p;
  p.id = nextId_++;
  p.kind = kind;
  p.model = model;
  p.a = a;
  p.b = b;
  p.pins = pinsFor(entry, a, b);
  if (p.pins.size() > 2) p.mid = p.pins[1];
  p.value = value;
  if (entry) p.code = entry->defaultCode;
  if (kind == PartKind::Wire) {
    // As on a real bench: red to a plus rail, black to a minus rail, anything else takes the next colour.
    auto railColor = [](const HoleRef& h) {
      if (!h.onRail) return -1;
      return h.rail == Breadboard::Rail::TopPlus || h.rail == Breadboard::Rail::BottomPlus ? 0 : 1;
    };
    p.color = railColor(a) >= 0 ? railColor(a) : railColor(b) >= 0 ? railColor(b) : 2 + wiresPlaced_++ % (kWireColors - 2);
  }
  parts_.push_back(p);
  circuitStale_ = true;
  ++revision_;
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
  p->pins = pinsFor(entryOf(*p), a, b);
  if (p->pins.size() > 2) p->mid = p->pins[1];
  circuitStale_ = true;
  ++revision_;
  return true;
}

bool BoardModel::remove(int id) {
  const auto it = std::find_if(parts_.begin(), parts_.end(), [&](const Part& p) { return p.id == id; });
  if (it == parts_.end()) return false;
  parts_.erase(it);
  circuitStale_ = true;
  ++revision_;
  return true;
}

void BoardModel::clear() {
  parts_.clear();
  wiresPlaced_ = 0;
  circuitStale_ = true;
  ++revision_;
}

const Part* BoardModel::find(int id) const {
  for (const Part& p : parts_)
    if (p.id == id) return &p;
  return nullptr;
}

Part* BoardModel::findMutable(int id) { return const_cast<Part*>(find(id)); }

// These three keep the wiring, so the running circuit is updated in place.

void BoardModel::setClosed(int id, bool closed) {
  Part* p = findMutable(id);
  if (!p || p->kind == PartKind::Wire || !entryOf(*p)->hasContact()) return;
  p->closed = closed;
  if (circuit_) circuit_->setSwitch(id, closed);
}

void BoardModel::setValue(int id, double value) {
  Part* p = findMutable(id);
  if (!p || value <= 0.0) return;
  const bool hasValue = p->kind == PartKind::Resistor || p->kind == PartKind::Capacitor || p->kind == PartKind::Potentiometer;
  if (!hasValue) return;
  p->value = value;
  ++revision_;
  if (circuit_) circuit_->setValue(*p);
}

void BoardModel::setColor(int id, int color) {
  Part* p = findMutable(id);
  if (!p || p->kind != PartKind::Wire) return;
  p->color = ((color % kWireColors) + kWireColors) % kWireColors;
  ++revision_;
}

void BoardModel::setPosition(int id, double position) {
  Part* p = findMutable(id);
  if (!p || p->kind == PartKind::Wire || !entryOf(*p)->hasPosition()) return;
  p->position = std::clamp(position, 0.0, 1.0);
  if (circuit_) circuit_->setValue(*p);
}

std::string BoardModel::pinoutOf(const Part& p) const {
  const CatalogEntry* e = entryOf(p);
  return !p.pinout.empty() ? p.pinout : e ? e->pinout : "";
}

void BoardModel::setPinout(int id, const std::string& pinout) {
  Part* p = findMutable(id);
  if (!p || p->kind != PartKind::Transistor) return;
  // It must be the same three letters in some order.
  std::string wanted = pinout, original = entryOf(*p)->pinout;
  std::sort(wanted.begin(), wanted.end());
  std::sort(original.begin(), original.end());
  if (wanted != original) return;
  p->pinout = pinout == entryOf(*p)->pinout ? "" : pinout;
  circuitStale_ = true;
  ++revision_;
}

void BoardModel::cyclePinout(int id) {
  const Part* p = find(id);
  if (!p || p->kind != PartKind::Transistor) return;
  std::string order = pinoutOf(*p);
  if (!std::next_permutation(order.begin(), order.end())) std::sort(order.begin(), order.end());
  setPinout(id, order);
}

void BoardModel::setCode(int id, const std::string& code) {
  Part* p = findMutable(id);
  if (!p || p->kind != PartKind::Chip || entryOf(*p)->chip != ChipType::Microcontroller) return;
  p->code = code;
  ++revision_;
  circuitStale_ = true;  // a fresh chip is built, which is a reset
}

// ---- simulation -------------------------------------------------------------

void BoardModel::rebuildCircuit() {
  auto fresh = std::make_unique<BoardCircuit>(parts_, catalog_, geometry_, battery_, circuit_.get());
  circuit_ = std::move(fresh);
  circuitStale_ = false;
}

void BoardModel::advance(double dt, int steps) {
  lastStep_ = dt;
  if (circuitStale_ || !circuit_) rebuildCircuit();
  const bool listening = hasSounders();
  for (int i = 0; i < steps; ++i) {
    if (!circuit_->step(dt)) ++failedSteps_;
    time_ += dt;
    if (listening) recordSound(dt);
    for (int ch = 0; ch < kProbes; ++ch) {
      if (!probes_[size_t(ch)]) continue;
      std::vector<float>& trace = traces_[size_t(ch)];
      trace.push_back(float(circuit_->holeVoltage(*probes_[size_t(ch)]).value_or(0.0)));
      if (trace.size() > 2 * kProbeSamples) trace.erase(trace.begin(), trace.end() - long(kProbeSamples));  // in bulk, not every step
    }
  }
  burnOutOverloadedParts();
}

void BoardModel::setProbe(int channel, std::optional<HoleRef> hole) {
  if (channel < 0 || channel >= kProbes) return;
  if (hole && !exists(*hole)) return;
  probes_[size_t(channel)] = hole;
  traces_[size_t(channel)].clear();
}

std::optional<double> BoardModel::holeVoltage(const HoleRef& h) const {
  return circuit_ ? circuit_->holeVoltage(h) : std::nullopt;
}

bool BoardModel::hasSounders() const {
  return std::any_of(parts_.begin(), parts_.end(), [](const Part& p) { return p.kind == PartKind::Sounder; });
}

// One audio sample: every sounder's contribution, each scaled so the battery's full voltage is 1.
void BoardModel::recordSound(double dt) {
  constexpr double kBuzzerHertz = 2000.0, kBuzzerStartsAt = 3.0;  // a buzzer's own pitch, and the voltage it needs
  double sample = 0.0;
  for (const Part& p : parts_) {
    if (p.kind != PartKind::Sounder) continue;
    const double v = voltage(p.id);
    if (entryOf(p)->sounder == CatalogEntry::Sounder::Speaker) {
      sample += v / kBatteryVolts;
    } else if (std::fabs(v) >= kBuzzerStartsAt) {
      // Its oscillator: a square wave, louder with more voltage.
      const bool high = std::fmod(time_ * kBuzzerHertz, 1.0) < 0.5;
      sample += (high ? 1.0 : -1.0) * std::fabs(v) / kBatteryVolts;
    }
  }
  (void)dt;
  sound_.push_back(float(std::clamp(sample, -1.0, 1.0)));
  if (sound_.size() > 40000) sound_.erase(sound_.begin(), sound_.begin() + 20000);  // nobody is listening: keep it bounded
}

void BoardModel::burnOutOverloadedParts() {
  for (Part& p : parts_) {
    if ((p.kind != PartKind::Led && p.kind != PartKind::Diode) || p.burnt) continue;
    const double limit = entryOf(p)->maxCurrent;
    if (limit > 0.0 && std::fabs(current(p.id)) > limit) {
      p.burnt = true;
      circuitStale_ = true;  // it conducts nothing from now on
    }
  }
}

double BoardModel::current(int id) const {
  const Part* p = find(id);
  return p && circuit_ ? circuit_->current(*p) : 0.0;
}

double BoardModel::voltage(int id) const {
  const auto v = legVoltages(id);
  return v[0] - v[2];
}

std::array<double, 3> BoardModel::legCurrents(int id) const {
  const Part* p = find(id);
  return p && circuit_ ? circuit_->legCurrents(*p) : std::array<double, 3>{0.0, 0.0, 0.0};
}

std::array<double, 3> BoardModel::legVoltages(int id) const {
  return circuit_ ? circuit_->legVoltages(id) : std::array<double, 3>{0.0, 0.0, 0.0};
}

std::vector<double> BoardModel::pinVoltages(int id) const {
  return circuit_ ? circuit_->pinVoltages(id) : std::vector<double>{};
}

std::vector<double> BoardModel::lights(int id) const {
  return circuit_ ? circuit_->lightCurrents(id) : std::vector<double>{};
}

std::string BoardModel::chipState(int id) const { return circuit_ ? circuit_->chipState(id) : ""; }

std::vector<std::string> BoardModel::chipConsole(int id) const {
  return circuit_ ? circuit_->chipConsole(id) : std::vector<std::string>{};
}

std::vector<std::string> BoardModel::displayText(int id) const {
  Chip::DisplayText text;
  return circuit_ && circuit_->displayText(id, text) ? text.lines : std::vector<std::string>{};
}

bool BoardModel::displayLit(int id) const {
  Chip::DisplayText text;
  return circuit_ && circuit_->displayText(id, text) && text.lit;
}

double BoardModel::batteryCurrent() const { return circuit_ ? circuit_->batteryCurrent() : 0.0; }

}  // namespace bsim
