#include "bsim/devices/chip.hpp"

#include <algorithm>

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

void Chip::addOutput(int pin, bool high, int railPin, double drop) {
  outputs_.push_back({pin, high ? 1.0 : 0.0, true, railPin, drop, -1.0});
}

void Chip::set(int pin, bool high) { setLevel(pin, high ? 1.0 : 0.0); }

void Chip::setLevel(int pin, double fraction) {
  if (Output* o = find(pin)) {
    o->level = fraction < 0.0 ? 0.0 : fraction > 1.0 ? 1.0 : fraction;
    o->volts = -1.0;
  }
}

void Chip::setVolts(int pin, double volts) {
  if (Output* o = find(pin)) o->volts = volts < 0.0 ? 0.0 : volts;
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
  const double g = 1.0 / outputOhms_;
  for (const Output& o : outputs_) {
    if (!o.driven) continue;
    const NodeId pin = node(o.pin);
    if (o.volts >= 0.0 || (o.level > 0.0 && o.level < 1.0)) {
      // A voltage between the rails: a source of that many volts above ground behind the output
      // resistance, written as the resistance to ground with a current fed into the pin.
      const double volts = o.volts >= 0.0 ? std::min(o.volts, supplyVolts_) : o.level * supplyVolts_;
      ctx.sys.conductance(pin, groundNode(), g);
      ctx.sys.current(groundNode(), pin, volts * g);
    } else if (o.level >= 1.0) {
      const NodeId rail = o.railPin > 0 ? node(o.railPin) : supplyNode();
      ctx.sys.conductance(pin, rail, g);
      if (o.drop > 0.0) ctx.sys.current(pin, rail, o.drop * g);  // the same, `drop` below the rail
    } else {
      ctx.sys.conductance(pin, groundNode(), g);
    }
  }
}

void Chip::accept(const Solution& sol, double dt) {
  const bool was = powered_;
  supplyVolts_ = supply(sol);
  powered_ = supplyVolts_ >= kMinimumSupply;
  if (powered_) update(sol, dt);
  else if (was) powerLost();
}

double Chip::current(const Solution& sol) const { return supply(sol) / quiescentOhms_; }

}  // namespace bsim
