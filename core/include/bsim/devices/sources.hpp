#pragma once

#include "bsim/solver/component.hpp"

namespace bsim {

// a is the positive terminal. current() is negative while the source delivers power.
class VoltageSource : public TwoTerminal {
 public:
  VoltageSource(NodeId pos, NodeId neg, double volts) : TwoTerminal(pos, neg), volts(volts) {}
  int branchCount() const override { return 1; }
  void stamp(StampContext& ctx) override;
  double current(const Solution& sol) const override { return sol.branch(branch_); }
  double volts;
};

// Drives `amps` from a to b through itself, i.e. out of terminal b.
class CurrentSource : public TwoTerminal {
 public:
  CurrentSource(NodeId a, NodeId b, double amps) : TwoTerminal(a, b), amps(amps) {}
  void stamp(StampContext& ctx) override;
  double current(const Solution&) const override { return amps; }
  double amps;
};

}  // namespace bsim
