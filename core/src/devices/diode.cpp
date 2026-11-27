#include "bsim/devices/diode.hpp"

#include <cmath>

#include "junction.hpp"

namespace bsim {

Diode::Diode(NodeId anode, NodeId cathode, DiodeModel m)
    : TwoTerminal(anode, cathode),
      m_(m),
      nVt_(m.n * junction::kThermalVoltage),
      vCrit_(junction::criticalVoltage(nVt_, m.is)) {}

void Diode::stamp(StampContext& ctx) {
  const double v = voltage(ctx.sol);
  const double limited = junction::limit(v, vLast_, nVt_, vCrit_);
  if (std::fabs(limited - v) > 1e-12) ctx.limited = true;
  vLast_ = limited;

  // Linearise i(v) around the limited voltage: i ≈ g·v + (i0 - g·v0).
  const double e = std::exp(limited / nVt_);
  const double g = m_.is / nVt_ * e + junction::kGmin;
  const double i = m_.is * (e - 1.0) + junction::kGmin * limited;
  ctx.sys.conductance(a, b, g);
  ctx.sys.current(a, b, i - g * limited);
}

double Diode::current(const Solution& sol) const {
  const double v = voltage(sol);
  return m_.is * (std::exp(v / nVt_) - 1.0) + junction::kGmin * v;
}

}  // namespace bsim
