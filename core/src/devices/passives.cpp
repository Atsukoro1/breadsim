#include "bsim/devices/passives.hpp"

namespace bsim {

void Resistor::stamp(StampContext& ctx) { ctx.sys.conductance(a, b, 1.0 / ohms); }

void Capacitor::stamp(StampContext& ctx) {
  if (ctx.dt <= 0.0) return;  // open circuit at DC
  // i = C/dt · (v - vPrev): a conductance in parallel with a current source.
  const double g = farads / ctx.dt;
  ctx.sys.conductance(a, b, g);
  ctx.sys.current(a, b, -g * vPrev_);
}

void Capacitor::accept(const Solution& sol, double dt) {
  const double v = voltage(sol);
  i_ = dt > 0.0 ? farads / dt * (v - vPrev_) : 0.0;
  vPrev_ = v;
}

void Inductor::stamp(StampContext& ctx) {
  // v = L/dt · (i - iPrev). At DC the right-hand side vanishes: v = 0.
  ctx.sys.voltageBranch(a, b, branch_);
  if (ctx.dt <= 0.0) return;
  const double r = henries / ctx.dt;
  const int row = ctx.sys.branchRow(branch_);
  ctx.sys.add(row, row, -r);
  ctx.sys.addRhs(row, -r * iPrev_);
}

void Inductor::accept(const Solution& sol, double) { iPrev_ = sol.branch(branch_); }

}  // namespace bsim
