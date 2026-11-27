#pragma once

#include "bsim/solver/component.hpp"

namespace bsim {

// A contact that is either closed (a milliohm) or open. It carries its own
// current unknown, so a closed contact is a clean equation (v = r·i) instead
// of a huge conductance that would swamp tiny ones nearby. Jumper wires are
// switches that stay closed.
class Switch : public TwoTerminal {
 public:
  static constexpr double kContactOhms = 1e-3;

  Switch(NodeId a, NodeId b, bool closed = false) : TwoTerminal(a, b), closed(closed) {}
  int branchCount() const override { return 1; }
  void stamp(StampContext& ctx) override;
  double current(const Solution& sol) const override { return sol.branch(branch_); }
  bool closed;
};

}  // namespace bsim
