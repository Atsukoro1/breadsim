#include "bsim/devices/switch.hpp"

namespace bsim {

void Switch::stamp(StampContext& ctx) {
  const int row = ctx.sys.branchRow(branch_);
  if (closed) {
    ctx.sys.voltageBranch(a, b, branch_);
    ctx.sys.add(row, row, -kContactOhms);  // v(a) - v(b) = r·i
  } else {
    ctx.sys.add(row, row, 1.0);  // i = 0
  }
}

}  // namespace bsim
