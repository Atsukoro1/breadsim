#pragma once

#include "bsim/solver/component.hpp"

namespace bsim {

class Resistor : public TwoTerminal {
 public:
  Resistor(NodeId a, NodeId b, double ohms) : TwoTerminal(a, b), ohms(ohms) {}
  void stamp(StampContext& ctx) override;
  double current(const Solution& sol) const override { return voltage(sol) / ohms; }
  double ohms;
};

// Backward Euler. Open at DC.
class Capacitor : public TwoTerminal {
 public:
  Capacitor(NodeId a, NodeId b, double farads, double v0 = 0.0)
      : TwoTerminal(a, b), farads(farads), vPrev_(v0) {}
  void stamp(StampContext& ctx) override;
  void accept(const Solution& sol, double dt) override;
  double current(const Solution&) const override { return i_; }
  double storedVoltage() const { return vPrev_; }
  double farads;

 private:
  double vPrev_;      // voltage at the last accepted step
  double i_ = 0.0;    // current during the last accepted step
};

// Backward Euler, with its current as an unknown. A short at DC.
class Inductor : public TwoTerminal {
 public:
  Inductor(NodeId a, NodeId b, double henries, double i0 = 0.0)
      : TwoTerminal(a, b), henries(henries), iPrev_(i0) {}
  int branchCount() const override { return 1; }
  void stamp(StampContext& ctx) override;
  void accept(const Solution& sol, double dt) override;
  double current(const Solution& sol) const override { return sol.branch(branch_); }
  double henries;

 private:
  double iPrev_;
};

}  // namespace bsim
