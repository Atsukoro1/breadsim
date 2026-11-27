#include "bsim/devices/chip.hpp"

namespace bsim {

namespace {
constexpr double kMinimumSupply = 2.0;  // volts; below this a chip does nothing
}

Chip::Chip(std::vector<NodeId> pins, int supplyPin, int groundPin)
    : pins_(std::move(pins)), supplyPin_(supplyPin), groundPin_(groundPin) {}

// ---- reading ----------------------------------------------------------------

unsigned Chip::read(const Solution& sol, std::initializer_list<int> pins) const {
  unsigned value = 0, bit = 0;
  for (int pin : pins) value |= unsigned(isHigh(sol, pin)) << bit++;
  return value;
}

bool Chip::rose(const Solution& sol, int pin, bool& wasHigh) const {
  const bool high = isHigh(sol, pin), edge = high && !wasHigh;
  wasHigh = high;
  return edge;
}

bool Chip::fell(const Solution& sol, int pin, bool& wasHigh) const {
  const bool high = isHigh(sol, pin), edge = !high && wasHigh;
  wasHigh = high;
  return edge;
}

// ---- driving ----------------------------------------------------------------

Chip::Output* Chip::find(int pin) {
  for (Output& o : outputs_)
    if (o.pin == pin) return &o;
  return nullptr;
}

void Chip::addOutput(int pin, bool high) { outputs_.push_back({pin, high, true}); }

void Chip::set(int pin, bool high) {
  if (Output* o = find(pin)) o->high = high;
}

void Chip::write(std::initializer_list<int> pins, unsigned value) {
  unsigned bit = 0;
  for (int pin : pins) set(pin, (value >> bit++) & 1u);
}

void Chip::drive(int pin, bool driven) {
  if (Output* o = find(pin)) o->driven = driven;
}

// ---- the solver's view ------------------------------------------------------

void Chip::stamp(StampContext& ctx) {
  ctx.sys.conductance(supplyNode(), groundNode(), 1.0 / quiescentOhms_);
  if (!powered_) return;  // unpowered outputs float
  for (const Output& o : outputs_)
    if (o.driven) ctx.sys.conductance(node(o.pin), o.high ? supplyNode() : groundNode(), 1.0 / outputOhms_);
}

void Chip::accept(const Solution& sol, double dt) {
  powered_ = supply(sol) >= kMinimumSupply;
  if (powered_) update(sol, dt);
}

double Chip::current(const Solution& sol) const { return supply(sol) / quiescentOhms_; }

}  // namespace bsim
