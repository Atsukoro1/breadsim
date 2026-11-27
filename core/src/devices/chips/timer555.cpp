#include "bsim/devices/chips.hpp"

namespace bsim {

namespace {
constexpr int kGnd = 1, kTrig = 2, kOut = 3, kReset = 4, kCtrl = 5, kThres = 6, kDisch = 7, kVcc = 8;
constexpr double kDividerOhms = 5000.0;  // each of the three resistors that give the chip its name
constexpr double kDischargeOhms = 10.0;  // the discharge transistor when on
constexpr double kResetBelow = 0.7;      // volts
}  // namespace

Timer555::Timer555(std::vector<NodeId> pins) : Chip(std::move(pins), kVcc, kGnd) {
  outputOhms_ = 10.0;
  addOutput(kOut, false);
}

void Timer555::stamp(StampContext& ctx) {
  Chip::stamp(ctx);
  // The internal divider puts CTRL at two thirds of the supply.
  ctx.sys.conductance(node(kVcc), node(kCtrl), 1.0 / kDividerOhms);
  ctx.sys.conductance(node(kCtrl), node(kGnd), 1.0 / (2.0 * kDividerOhms));
  // While the output is low, the discharge pin is shorted to ground.
  if (powered() && !latch_) ctx.sys.conductance(node(kDisch), node(kGnd), 1.0 / kDischargeOhms);
}

void Timer555::update(const Solution& sol, double) {
  const double upper = volts(sol, kCtrl), lower = upper / 2.0;
  if (volts(sol, kReset) < kResetBelow) latch_ = false;
  else if (volts(sol, kTrig) < lower) latch_ = true;  // trigger wins over threshold
  else if (volts(sol, kThres) > upper) latch_ = false;
  set(kOut, latch_);
}

}  // namespace bsim
