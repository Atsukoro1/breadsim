#pragma once

#include <vector>

#include "bsim/solver/mna.hpp"

namespace bsim {

// A solved state: node voltages followed by branch currents.
struct Solution {
  std::vector<double> x;
  int nodeCount = 1;

  // Reads before the first solve, or of a part added since, give 0 rather than garbage.
  double at(int i) const { return i >= 0 && i < static_cast<int>(x.size()) ? x[i] : 0.0; }
  double v(NodeId n) const { return at(n - 1); }
  double branch(int b) const { return b < 0 ? 0.0 : at(nodeCount - 1 + b); }
};

// What a component is handed when asked to add itself to the equations.
struct StampContext {
  MnaSystem& sys;
  const Solution& sol;   // current Newton iterate
  double dt;             // 0 means DC operating point
  bool limited = false;  // set by a part that clamped a voltage this iteration
};

// Anything that contributes equations to the circuit.
class Component {
 public:
  virtual ~Component() = default;

  // How many extra current unknowns this part needs.
  virtual int branchCount() const { return 0; }
  // Nonlinear parts are re-stamped until the solution stops moving.
  virtual bool nonlinear() const { return false; }
  virtual void stamp(StampContext& ctx) = 0;
  // Called once a solve is accepted, so parts with memory can update it.
  virtual void accept(const Solution&, double /*dt*/) {}
  // The part's main current: from a to b for two-terminal parts.
  virtual double current(const Solution& sol) const = 0;

  void setBranch(int b) { branch_ = b; }

 protected:
  int branch_ = -1;  // index of this part's first current unknown
};

class TwoTerminal : public Component {
 public:
  TwoTerminal(NodeId a, NodeId b) : a(a), b(b) {}
  double voltage(const Solution& sol) const { return sol.v(a) - sol.v(b); }
  NodeId a, b;
};

}  // namespace bsim
