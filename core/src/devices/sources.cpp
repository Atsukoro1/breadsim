#include "bsim/devices/sources.hpp"

namespace bsim {

void VoltageSource::stamp(StampContext& ctx) {
  ctx.sys.voltageBranch(a, b, branch_);
  ctx.sys.addRhs(ctx.sys.branchRow(branch_), volts);
}

void CurrentSource::stamp(StampContext& ctx) { ctx.sys.current(a, b, amps); }

}  // namespace bsim
