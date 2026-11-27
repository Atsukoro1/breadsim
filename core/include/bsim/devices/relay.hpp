#pragma once

#include "bsim/solver/component.hpp"

namespace bsim {

// A relay: a coil that works a change-over contact. With enough voltage on
// the coil, the common contact leaves the normally-closed one and touches the
// normally-open one; it lets go again at a lower voltage, as real relays do.
// The contact moves between steps, so the solver sees only resistances.
class Relay : public Component {
 public:
  static constexpr double kCoilOhms = 400.0, kContactOhms = 0.05;
  static constexpr double kPullsInAt = 5.0, kLetsGoAt = 2.0;  // volts across the coil

  Relay(NodeId coilA, NodeId coilB, NodeId common, NodeId normallyOpen, NodeId normallyClosed)
      : coilA_(coilA), coilB_(coilB), common_(common), open_(normallyOpen), closed_(normallyClosed) {}

  void stamp(StampContext& ctx) override;
  void accept(const Solution& sol, double dt) override;
  // The coil's current.
  double current(const Solution& sol) const override { return (sol.v(coilA_) - sol.v(coilB_)) / kCoilOhms; }
  bool energised() const { return energised_; }

 private:
  NodeId coilA_, coilB_, common_, open_, closed_;
  bool energised_ = false;
};

}  // namespace bsim
