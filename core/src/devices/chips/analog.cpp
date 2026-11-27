#include <algorithm>
#include <cmath>

#include "bsim/devices/chips.hpp"

namespace bsim {

// ---- LM393 ------------------------------------------------------------------

Comparators393::Comparators393(std::vector<NodeId> pins) : ChipOf(std::move(pins), 8, 4) {
  quiescentOhms_ = 20e3;
  for (int pin : {1, 7}) {
    addOutput(pin, false);  // can only pull low...
    drive(pin, false);      // ...and starts off letting go
  }
}

void Comparators393::update(const Solution& sol, double) {
  drive(1, volts(sol, 2) > volts(sol, 3));
  drive(7, volts(sol, 6) > volts(sol, 5));
}

// ---- op-amp -----------------------------------------------------------------

namespace {
constexpr double kGainBandwidth = 6.2832e6;  // rad/s: unity gain at 1 MHz
constexpr double kOutputOhms = 50.0;
constexpr double kHeadroom = 1.5;            // the output cannot come closer than this to the supply
constexpr double kFloor = 0.02;              // ...or than this to ground
constexpr double kMinimumSupply = 3.0;
}  // namespace

OpAmp::OpAmp(NodeId plus, NodeId minus, NodeId out, NodeId supply, NodeId ground)
    : plus_(plus), minus_(minus), out_(out), supply_(supply), ground_(ground) {}

void OpAmp::stamp(StampContext& ctx) {
  MnaSystem& s = ctx.sys;
  const int row = s.branchRow(branch_), out = s.nodeRow(out_);
  s.add(out, row, 1.0);  // the branch current flows from the output pin into the amplifier
  if (mode_ == Mode::Off || ctx.dt <= 0.0) {
    s.add(row, row, 1.0);  // i = 0: the output floats
    return;
  }

  // Whatever the output delivers comes in through the supply pin, and whatever
  // it absorbs leaves through the ground pin. Which of the two applies depends
  // on the direction of the current, taken from the last iterate.
  const double flowing = ctx.sol.branch(branch_);
  const bool sourcing = flowing < 0.0;  // current coming out of the output pin
  if (sourcing != sourcing_ && std::fabs(flowing) > 1e-6) ctx.limited = true;  // direction changed: solve again
  sourcing_ = sourcing;
  s.add(s.nodeRow(sourcing ? supply_ : ground_), row, -1.0);

  // Behind the output resistance sits a source E: v(out) - R·i = E.
  s.add(row, out, 1.0);
  s.add(row, row, -kOutputOhms);

  // Where would E go this step if nothing stopped it? E = held + k·dt·(v+ - v-).
  const double gain = kGainBandwidth * ctx.dt;
  const double free = held_ + gain * (ctx.sol.v(plus_) - ctx.sol.v(minus_));
  const double high = ctx.sol.v(supply_) - kHeadroom, low = ctx.sol.v(ground_) + kFloor;
  // Move one state at a time. From the linear range the output can hit a limit;
  // from a limit it can only come back into the linear range. (Jumping straight
  // from one limit to the other on the strength of a guess makes the solver flip
  // between them for ever, because each guess is made at the other's voltages.)
  Mode now = mode_;
  if (mode_ == Mode::Linear) now = free > high ? Mode::High : free < low ? Mode::Low : Mode::Linear;
  else if (mode_ == Mode::High && free < high) now = Mode::Linear;
  else if (mode_ == Mode::Low && free > low) now = Mode::Linear;
  if (now != mode_) ctx.limited = true;  // the picture changed: solve again before trusting it
  mode_ = now;

  if (now == Mode::Linear) {
    s.add(row, s.nodeRow(plus_), -gain);
    s.add(row, s.nodeRow(minus_), gain);
    s.addRhs(row, held_);
  } else if (now == Mode::High) {
    s.add(row, s.nodeRow(supply_), -1.0);  // E = supply - headroom
    s.addRhs(row, -kHeadroom);
  } else {
    s.add(row, s.nodeRow(ground_), -1.0);  // E = ground + floor
    s.addRhs(row, kFloor);
  }
}

void OpAmp::accept(const Solution& sol, double) {
  if (sol.v(supply_) - sol.v(ground_) < kMinimumSupply) {
    mode_ = Mode::Off;
    held_ = sol.v(ground_);
    return;
  }
  const double high = sol.v(supply_) - kHeadroom, low = sol.v(ground_) + kFloor;
  if (mode_ == Mode::Off) {
    mode_ = Mode::Linear;  // just powered up: start from wherever the output sits
    held_ = std::clamp(sol.v(out_), low, high);
    return;
  }
  held_ = std::clamp(sol.v(out_) - kOutputOhms * sol.branch(branch_), low, high);
}

}  // namespace bsim
