#pragma once

// Shared by the semiconductor models: the constants and the voltage limiting
// that keep Newton's method stable on a pn junction's exponential.

#include <cmath>

namespace bsim::junction {

inline constexpr double kThermalVoltage = 0.025852;  // kT/q at 300 K
inline constexpr double kGmin = 1e-12;               // small conductance across every junction

// Above this voltage the exponential is steep enough to need limiting.
inline double criticalVoltage(double vt, double is) { return vt * std::log(vt / (std::sqrt(2.0) * is)); }

// SPICE's "pnjlim": a large step up the exponential is replaced by a logarithmic one.
inline double limit(double vNew, double vOld, double vt, double vCrit) {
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

}  // namespace bsim::junction
