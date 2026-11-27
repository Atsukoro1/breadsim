#include "bsim/components.hpp"

#include <algorithm>
#include <cmath>

namespace bsim {

namespace {

constexpr double kThermalVoltage = 0.025852;  // kT/q at 300 K
constexpr double kJunctionGmin = 1e-12;

// SPICE's junction limiting: stops Newton from jumping far up the exponential.
double limitJunction(double vNew, double vOld, double vt, double vCrit) {
  if (vNew > vCrit && std::fabs(vNew - vOld) > 2.0 * vt) {
    if (vOld > 0.0) {
      const double arg = 1.0 + (vNew - vOld) / vt;
      vNew = arg > 0.0 ? vOld + vt * std::log(arg) : vCrit;
    } else {
      vNew = vt * std::log(vNew / vt);
    }
  }
  return vNew;
}

}  // namespace

void Resistor::stamp(StampContext& ctx) { ctx.sys.conductance(a, b, 1.0 / ohms); }

void Switch::stamp(StampContext& ctx) {
  const int br = ctx.sys.branchRow(branch_);
  if (closed) {
    ctx.sys.voltageBranch(a, b, branch_);
    ctx.sys.add(br, br, -kContactOhms);  // v(a) - v(b) = r·i
  } else {
    ctx.sys.add(br, br, 1.0);  // i = 0
  }
}

void VoltageSource::stamp(StampContext& ctx) {
  ctx.sys.voltageBranch(a, b, branch_);
  ctx.sys.addRhs(ctx.sys.branchRow(branch_), volts);
}

void CurrentSource::stamp(StampContext& ctx) { ctx.sys.current(a, b, amps); }

Diode::Diode(NodeId anode, NodeId cathode, DiodeModel m)
    : TwoTerminal(anode, cathode),
      m_(m),
      nVt_(m.n * kThermalVoltage),
      vCrit_(nVt_ * std::log(nVt_ / (std::sqrt(2.0) * m.is))) {}

void Diode::stamp(StampContext& ctx) {
  const double v = voltage(ctx.sol);
  const double vl = limitJunction(v, vLast_, nVt_, vCrit_);
  if (std::fabs(vl - v) > 1e-12) ctx.limited = true;
  vLast_ = vl;

  // Linearise i(v) around vl: i ≈ g·v + (i(vl) - g·vl).
  const double e = std::exp(vl / nVt_);
  const double g = m_.is / nVt_ * e + kJunctionGmin;
  const double i = m_.is * (e - 1.0) + kJunctionGmin * vl;
  ctx.sys.conductance(a, b, g);
  ctx.sys.current(a, b, i - g * vl);
}

double Diode::current(const Solution& sol) const {
  const double v = voltage(sol);
  return m_.is * (std::exp(v / nVt_) - 1.0) + kJunctionGmin * v;
}

Bjt::Bjt(NodeId collector, NodeId base, NodeId emitter, BjtModel m)
    : c(collector),
      b(base),
      e(emitter),
      m_(m),
      vtf_(m.nf * kThermalVoltage),
      vtr_(m.nr * kThermalVoltage),
      vcritF_(vtf_ * std::log(vtf_ / (std::sqrt(2.0) * m.is))),
      vcritR_(vtr_ * std::log(vtr_ / (std::sqrt(2.0) * m.is))) {}

Bjt::Currents Bjt::evaluate(double vbe, double vbc) const {
  const double ef = std::exp(vbe / vtf_), er = std::exp(vbc / vtr_);
  const double forward = m_.is * (ef - 1.0), reverse = m_.is * (er - 1.0);
  const double gf = m_.is / vtf_ * ef, gr = m_.is / vtr_ * er;
  Currents k;
  k.ic = forward - reverse * (1.0 + 1.0 / m_.br);
  k.ib = forward / m_.bf + reverse / m_.br;
  k.gcbe = gf;
  k.gcbc = -gr * (1.0 + 1.0 / m_.br);
  k.gbbe = gf / m_.bf;
  k.gbbc = gr / m_.br;
  return k;
}

void Bjt::stamp(StampContext& ctx) {
  // A PNP is an NPN with every voltage and current negated.
  const double p = m_.pnp ? -1.0 : 1.0;
  const double vbe = p * (ctx.sol.v(b) - ctx.sol.v(e)), vbc = p * (ctx.sol.v(b) - ctx.sol.v(c));
  const double vbeL = limitJunction(vbe, vbeLast_, vtf_, vcritF_);
  const double vbcL = limitJunction(vbc, vbcLast_, vtr_, vcritR_);
  if (std::fabs(vbeL - vbe) > 1e-12 || std::fabs(vbcL - vbc) > 1e-12) ctx.limited = true;
  vbeLast_ = vbeL;
  vbcLast_ = vbcL;

  const Currents k = evaluate(vbeL, vbcL);
  // Linearised terminal currents: I = g_be·(vb - ve) + g_bc·(vb - vc) + constant.
  const double constC = p * (k.ic - k.gcbe * vbeL - k.gcbc * vbcL);
  const double constB = p * (k.ib - k.gbbe * vbeL - k.gbbc * vbcL);
  MnaSystem& s = ctx.sys;
  const int rc = s.nodeRow(c), rb = s.nodeRow(b), re = s.nodeRow(e);
  s.add(rc, rb, k.gcbe + k.gcbc);
  s.add(rc, re, -k.gcbe);
  s.add(rc, rc, -k.gcbc);
  s.addRhs(rc, -constC);
  s.add(rb, rb, k.gbbe + k.gbbc);
  s.add(rb, re, -k.gbbe);
  s.add(rb, rc, -k.gbbc);
  s.addRhs(rb, -constB);
  // The emitter carries whatever enters the other two terminals.
  s.add(re, rb, -(k.gcbe + k.gcbc + k.gbbe + k.gbbc));
  s.add(re, re, k.gcbe + k.gbbe);
  s.add(re, rc, k.gcbc + k.gbbc);
  s.addRhs(re, constC + constB);
  s.conductance(b, e, kJunctionGmin);
  s.conductance(b, c, kJunctionGmin);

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
  const double p = m_.pnp ? -1.0 : 1.0;
  return p * evaluate(p * (sol.v(b) - sol.v(e)), p * (sol.v(b) - sol.v(c))).ic;
}

double Bjt::baseCurrent(const Solution& sol) const {
  const double p = m_.pnp ? -1.0 : 1.0;
  return p * evaluate(p * (sol.v(b) - sol.v(e)), p * (sol.v(b) - sol.v(c))).ib;
}

Fet::Fet(NodeId drain, NodeId gate, NodeId source, FetModel m) : d(drain), g(gate), s(source), m_(m) {}

Fet::Channel Fet::channel(double vgs, double vds) const {
  if (vds < 0.0) {
    // Drain and source swap roles: the same device seen from the other end.
    const Channel r = channel(vgs - vds, -vds);
    return {-r.id, -r.gm, r.gm + r.gds};
  }
  const double beta = m_.jfet ? 2.0 * m_.beta : m_.beta;  // the JFET law has no factor of one half
  const double vov = vgs - m_.vt0;
  if (vov <= 0.0) return {0.0, 0.0, 0.0};
  const double clm = 1.0 + m_.lambda * vds;
  if (vds >= vov)  // saturation
    return {0.5 * beta * vov * vov * clm, beta * vov * clm, 0.5 * beta * vov * vov * m_.lambda};
  const double core = vov * vds - 0.5 * vds * vds;  // triode
  return {beta * core * clm, beta * vds * clm, beta * (vov - vds) * clm + beta * core * m_.lambda};
}

void Fet::stamp(StampContext& ctx) {
  const double p = m_.pChannel ? -1.0 : 1.0;
  double vgs = p * (ctx.sol.v(g) - ctx.sol.v(s)), vds = p * (ctx.sol.v(d) - ctx.sol.v(s));
  // Keep Newton from leaping across the square law in one go.
  const double vgsL = std::clamp(vgs, vgsLast_ - 2.0, vgsLast_ + 2.0);
  const double vdsL = std::clamp(vds, vdsLast_ - 6.0, vdsLast_ + 6.0);
  if (vgsL != vgs || vdsL != vds) ctx.limited = true;
  vgsLast_ = vgs = vgsL;
  vdsLast_ = vds = vdsL;

  const Channel k = channel(vgs, vds);
  // Drain current, linearised: I = gm·(vg - vs) + gds·(vd - vs) + constant.
  const double constant = p * (k.id - k.gm * vgs - k.gds * vds);
  MnaSystem& sys = ctx.sys;
  const int rd = sys.nodeRow(d), rg = sys.nodeRow(g), rs = sys.nodeRow(s);
  sys.add(rd, rg, k.gm);
  sys.add(rd, rd, k.gds);
  sys.add(rd, rs, -(k.gm + k.gds));
  sys.addRhs(rd, -constant);
  sys.add(rs, rg, -k.gm);
  sys.add(rs, rd, -k.gds);
  sys.add(rs, rs, k.gm + k.gds);
  sys.addRhs(rs, constant);
  sys.conductance(d, s, kJunctionGmin);
  sys.conductance(g, s, kJunctionGmin);

  if (ctx.dt > 0.0) {  // gate capacitances, backward Euler
    const double ggs = m_.cgs / ctx.dt, ggd = m_.cgd / ctx.dt;
    sys.conductance(g, s, ggs);
    sys.current(g, s, -ggs * vgsHeld_);
    sys.conductance(g, d, ggd);
    sys.current(g, d, -ggd * vgdHeld_);
  }
}

void Fet::accept(const Solution& sol, double) {
  vgsHeld_ = sol.v(g) - sol.v(s);
  vgdHeld_ = sol.v(g) - sol.v(d);
}

double Fet::drainCurrent(const Solution& sol) const {
  const double p = m_.pChannel ? -1.0 : 1.0;
  return p * channel(p * (sol.v(g) - sol.v(s)), p * (sol.v(d) - sol.v(s))).id;
}

void Capacitor::stamp(StampContext& ctx) {
  if (ctx.dt <= 0.0) return;  // open circuit at DC
  // Backward Euler: i = C/dt · (v - vPrev).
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
  // Backward Euler: v = L/dt · (i - iPrev). At DC it is a short: v = 0.
  ctx.sys.voltageBranch(a, b, branch_);
  if (ctx.dt <= 0.0) return;
  const double r = henries / ctx.dt;
  const int br = ctx.sys.branchRow(branch_);
  ctx.sys.add(br, br, -r);
  ctx.sys.addRhs(br, -r * iPrev_);
}

void Inductor::accept(const Solution& sol, double) { iPrev_ = sol.branch(branch_); }

}  // namespace bsim
