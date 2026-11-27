#include "bsim/devices/fet.hpp"

#include <algorithm>

#include "junction.hpp"

namespace bsim {

namespace {
// The most a voltage may move in one Newton iteration, so the solver does not
// leap across the square law in one go.
constexpr double kMaxGateStep = 2.0, kMaxDrainStep = 6.0;
}  // namespace

Fet::Fet(NodeId drain, NodeId gate, NodeId source, FetModel m) : d(drain), g(gate), s(source), m_(m) {}

Fet::Channel Fet::channel(double vgs, double vds) const {
  if (vds < 0.0) {
    // Drain and source swap roles: the same device seen from the other end.
    const Channel r = channel(vgs - vds, -vds);
    return {-r.id, -r.gm, r.gm + r.gds};
  }
  const double beta = m_.jfet ? 2.0 * m_.beta : m_.beta;  // the JFET law has no factor of one half
  const double overdrive = vgs - m_.vt0;
  if (overdrive <= 0.0) return {0.0, 0.0, 0.0};  // cut off

  const double clm = 1.0 + m_.lambda * vds;
  if (vds >= overdrive)  // saturation
    return {0.5 * beta * overdrive * overdrive * clm, beta * overdrive * clm, 0.5 * beta * overdrive * overdrive * m_.lambda};
  const double core = overdrive * vds - 0.5 * vds * vds;  // triode
  return {beta * core * clm, beta * vds * clm, beta * (overdrive - vds) * clm + beta * core * m_.lambda};
}

void Fet::stamp(StampContext& ctx) {
  const double p = sign();
  const double vgsRaw = p * (ctx.sol.v(g) - ctx.sol.v(s)), vdsRaw = p * (ctx.sol.v(d) - ctx.sol.v(s));
  const double vgs = std::clamp(vgsRaw, vgsLast_ - kMaxGateStep, vgsLast_ + kMaxGateStep);
  const double vds = std::clamp(vdsRaw, vdsLast_ - kMaxDrainStep, vdsLast_ + kMaxDrainStep);
  if (vgs != vgsRaw || vds != vdsRaw) ctx.limited = true;
  vgsLast_ = vgs;
  vdsLast_ = vds;

  // Drain current, linearised: I = gm·(vg - vs) + gds·(vd - vs) + constant.
  const Channel k = channel(vgs, vds);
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

  sys.conductance(d, s, junction::kGmin);
  sys.conductance(g, s, junction::kGmin);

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
  const double p = sign();
  return p * channel(p * (sol.v(g) - sol.v(s)), p * (sol.v(d) - sol.v(s))).id;
}

}  // namespace bsim
