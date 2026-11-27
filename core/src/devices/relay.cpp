#include "bsim/devices/relay.hpp"

#include <cmath>

namespace bsim {

void Relay::stamp(StampContext& ctx) {
  ctx.sys.conductance(coilA_, coilB_, 1.0 / kCoilOhms);
  ctx.sys.conductance(common_, energised_ ? open_ : closed_, 1.0 / kContactOhms);
}

void Relay::accept(const Solution& sol, double) {
  const double volts = std::fabs(sol.v(coilA_) - sol.v(coilB_));  // a plain coil works either way round
  if (volts >= kPullsInAt) energised_ = true;
  else if (volts <= kLetsGoAt) energised_ = false;
}

}  // namespace bsim
