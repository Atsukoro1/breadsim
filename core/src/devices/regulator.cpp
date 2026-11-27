#include "bsim/devices/regulator.hpp"

#include <algorithm>

namespace bsim {

namespace {
constexpr int kMaxFlips = 8;
constexpr double kSmallAmps = 1e-6, kSmallVolts = 1e-4;
}  // namespace

Regulator::Regulator(NodeId in, NodeId out, NodeId ground, Model model)
    : inNode_(in), outNode_(out), ground_(ground), model_(model) {}

Regulator::Mode Regulator::wanted(const StampContext& ctx) const {
  const double in = ctx.sol.v(inNode_) - ctx.sol.v(ground_), out = ctx.sol.v(outNode_) - ctx.sol.v(ground_);
  const double target = std::min(model_.volts, in - model_.dropout);
  const Mode on = in - model_.dropout >= model_.volts ? Mode::Regulating : Mode::Dropout;
  if (target <= 0.0) return Mode::Off;
  if (mode_ == Mode::Off) return out < target - kSmallVolts ? on : Mode::Off;
  return ctx.sol.branch(branch_) < -kSmallAmps ? Mode::Off : on;  // it cannot take current in at OUT
}

void Regulator::stamp(StampContext& ctx) {
  MnaSystem& s = ctx.sys;
  if (model_.quiescentOhms > 0.0) s.conductance(inNode_, ground_, 1.0 / model_.quiescentOhms);

  if (const Mode now = wanted(ctx); now != mode_ && flips_ < kMaxFlips) {
    mode_ = now;
    ++flips_;
    ctx.limited = true;  // the picture changed: solve again before trusting it
  }

  // The branch current comes in at IN and goes out at OUT.
  const int row = s.branchRow(branch_), in = s.nodeRow(inNode_), out = s.nodeRow(outNode_), ground = s.nodeRow(ground_);
  s.add(in, row, 1.0);
  s.add(out, row, -1.0);
  if (mode_ == Mode::Off) {
    s.add(row, row, 1.0);  // i = 0
    return;
  }
  // Behind the output resistance sits a source: v(out) + R i = volts above ground, or the input less the dropout.
  s.add(row, out, 1.0);
  s.add(row, row, model_.outputOhms);
  if (mode_ == Mode::Regulating) {
    s.add(row, ground, -1.0);
    s.addRhs(row, model_.volts);
  } else {
    s.add(row, in, -1.0);
    s.addRhs(row, -model_.dropout);
  }
}

void Regulator::accept(const Solution& sol, double) {
  flips_ = 0;
  out_ = sol.v(outNode_) - sol.v(ground_);
}

}  // namespace bsim
