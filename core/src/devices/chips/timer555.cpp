#include "bsim/devices/chips.hpp"

namespace bsim {

namespace {
constexpr int kGnd = 1, kTrig = 2, kOut = 3, kReset = 4, kCtrl = 5, kThres = 6, kDisch = 7, kVcc = 8;
constexpr double kDividerOhms = 5000.0;  // each of the three resistors that give the chip its name
constexpr double kDischargeOhms = 10.0;  // the discharge transistor when on
constexpr double kResetBelow = 0.7;      // volts
constexpr double kLookAhead = 0.7;       // steps the comparators look ahead
}  // namespace

Timer555::Timer555(std::vector<NodeId> pins) : ChipOf(std::move(pins), kVcc, kGnd) {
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
  // The output can only change at the next step, so the comparators look half a step
  // ahead along each input's slope. Without that every switch is a whole step late, and an
  // oscillator near the top of the audio range comes out a fifth flat.
  const double trigNow = volts(sol, kTrig), thresNow = volts(sol, kThres);
  if (!seenInputs_) {
    lastTrig_ = trigNow;
    lastThres_ = thresNow;
    seenInputs_ = true;
  }
  const double trig = trigNow + kLookAhead * (trigNow - lastTrig_), thres = thresNow + kLookAhead * (thresNow - lastThres_);
  lastTrig_ = trigNow;
  lastThres_ = thresNow;
  if (volts(sol, kReset) < kResetBelow) latch_ = false;
  else if (trig < lower) latch_ = true;  // trigger wins over threshold
  else if (thres > upper) latch_ = false;
  set(kOut, latch_);
}

}  // namespace bsim
