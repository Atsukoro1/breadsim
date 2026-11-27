#pragma once

#include "bsim/solver/component.hpp"

namespace bsim {

struct DiodeModel {
  double is = 1e-14;  // saturation current [A]
  double n = 1.0;     // emission coefficient
  double rs = 0.0;    // series resistance [ohm]; the Diode itself ignores it, the board adds a resistor

  static DiodeModel silicon() { return {1e-14, 1.0}; }
  static DiodeModel redLed() { return {1e-18, 2.0}; }
};

// Shockley diode. a is the anode, b the cathode.
class Diode : public TwoTerminal {
 public:
  Diode(NodeId anode, NodeId cathode, DiodeModel m = {});
  bool nonlinear() const override { return true; }
  void stamp(StampContext& ctx) override;
  double current(const Solution& sol) const override;

 private:
  DiodeModel m_;
  double nVt_, vCrit_;
  double vLast_ = 0.0;  // junction voltage used in the previous iteration
};

}  // namespace bsim
