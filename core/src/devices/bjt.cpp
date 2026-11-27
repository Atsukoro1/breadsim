#include "bsim/devices/bjt.hpp"

#include <cmath>

#include "junction.hpp"

namespace bsim {

Bjt::Bjt(NodeId collector, NodeId base, NodeId emitter, BjtModel m)
    : c(collector),
      b(base),
      e(emitter),
      m_(m),
      vtf_(m.nf * junction::kThermalVoltage),
      vtr_(m.nr * junction::kThermalVoltage),
      vcritF_(junction::criticalVoltage(vtf_, m.is)),
      vcritR_(junction::criticalVoltage(vtr_, m.is)) {}

Bjt::Currents Bjt::evaluate(double vbe, double vbc) const {
  const double ef = std::exp(vbe / vtf_), er = std::exp(vbc / vtr_);
  const double forward = m_.is * (ef - 1.0), reverse = m_.is * (er - 1.0);
  const double gf = m_.is / vtf_ * ef, gr = m_.is / vtr_ * er;
  Currents k;
  k.ic = forward - reverse * (1.0 + 1.0 / m_.br);
  k.ib = forward / m_.bf + reverse / m_.br;
  k.dIcDvbe = gf;
  k.dIcDvbc = -gr * (1.0 + 1.0 / m_.br);
  k.dIbDvbe = gf / m_.bf;
  k.dIbDvbc = gr / m_.br;
  return k;
}

void Bjt::stamp(StampContext& ctx) {
  const double p = sign();
  const double vbe = p * (ctx.sol.v(b) - ctx.sol.v(e)), vbc = p * (ctx.sol.v(b) - ctx.sol.v(c));
  const double vbeL = junction::limit(vbe, vbeLast_, vtf_, vcritF_);
  const double vbcL = junction::limit(vbc, vbcLast_, vtr_, vcritR_);
  if (std::fabs(vbeL - vbe) > 1e-12 || std::fabs(vbcL - vbc) > 1e-12) ctx.limited = true;
  vbeLast_ = vbeL;
  vbcLast_ = vbcL;

  // Linearised terminal currents: I = g_be·(vb - ve) + g_bc·(vb - vc) + constant.
  const Currents k = evaluate(vbeL, vbcL);
  const double constC = p * (k.ic - k.dIcDvbe * vbeL - k.dIcDvbc * vbcL);
  const double constB = p * (k.ib - k.dIbDvbe * vbeL - k.dIbDvbc * vbcL);

  MnaSystem& s = ctx.sys;
  const int rc = s.nodeRow(c), rb = s.nodeRow(b), re = s.nodeRow(e);
  // Collector row.
  s.add(rc, rb, k.dIcDvbe + k.dIcDvbc);
  s.add(rc, re, -k.dIcDvbe);
  s.add(rc, rc, -k.dIcDvbc);
  s.addRhs(rc, -constC);
  // Base row.
  s.add(rb, rb, k.dIbDvbe + k.dIbDvbc);
  s.add(rb, re, -k.dIbDvbe);
  s.add(rb, rc, -k.dIbDvbc);
  s.addRhs(rb, -constB);
  // Emitter row: it carries whatever enters the other two terminals.
  s.add(re, rb, -(k.dIcDvbe + k.dIcDvbc + k.dIbDvbe + k.dIbDvbc));
  s.add(re, re, k.dIcDvbe + k.dIbDvbe);
  s.add(re, rc, k.dIcDvbc + k.dIbDvbc);
  s.addRhs(re, constC + constB);

  s.conductance(b, e, junction::kGmin);
  s.conductance(b, c, junction::kGmin);

  if (ctx.dt > 0.0) {  // junction capacitances, backward Euler
    const double gbe = m_.cbe / ctx.dt, gbc = m_.cbc / ctx.dt;
    s.conductance(b, e, gbe);
    s.current(b, e, -gbe * vbeHeld_);
    s.conductance(b, c, gbc);
    s.current(b, c, -gbc * vbcHeld_);
  }
}

void Bjt::accept(const Solution& sol, double) {
  vbeHeld_ = sol.v(b) - sol.v(e);
  vbcHeld_ = sol.v(b) - sol.v(c);
}

double Bjt::collectorCurrent(const Solution& sol) const {
  const double p = sign();
  return p * evaluate(p * (sol.v(b) - sol.v(e)), p * (sol.v(b) - sol.v(c))).ic;
}

double Bjt::baseCurrent(const Solution& sol) const {
  const double p = sign();
  return p * evaluate(p * (sol.v(b) - sol.v(e)), p * (sol.v(b) - sol.v(c))).ib;
}

}  // namespace bsim
