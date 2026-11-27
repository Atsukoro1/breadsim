#pragma once

#include "bsim/solver/component.hpp"

namespace bsim {

struct BjtModel {
  bool pnp = false;
  double is = 1e-14;  // transport saturation current [A]
  double bf = 100.0;  // forward gain
  double br = 1.0;    // reverse gain
  double nf = 1.0;    // forward emission coefficient
  double nr = 1.0;    // reverse emission coefficient
  // Charge stored at the junctions [F]. Without it a switching transistor would
  // change state in zero time, which no solver can follow.
  double cbe = 0.0;
  double cbc = 0.0;
};

// Bipolar transistor, Ebers-Moll transport model. A PNP is an NPN with every
// voltage and current negated. current() is the collector current.
class Bjt : public Component {
 public:
  Bjt(NodeId collector, NodeId base, NodeId emitter, BjtModel m = {});
  bool nonlinear() const override { return true; }
  void stamp(StampContext& ctx) override;
  void accept(const Solution& sol, double dt) override;
  double current(const Solution& sol) const override { return collectorCurrent(sol); }

  // Currents flowing into the device at each terminal.
  double collectorCurrent(const Solution& sol) const;
  double baseCurrent(const Solution& sol) const;

  NodeId c, b, e;

 private:
  // Terminal currents and their derivatives, in the NPN sense.
  struct Currents {
    double ic, ib;
    double dIcDvbe, dIcDvbc, dIbDvbe, dIbDvbc;
  };
  Currents evaluate(double vbe, double vbc) const;
  double sign() const { return m_.pnp ? -1.0 : 1.0; }

  BjtModel m_;
  double vtf_, vtr_, vcritF_, vcritR_;
  double vbeLast_ = 0.0, vbcLast_ = 0.0;  // junction voltages used in the previous iteration
  double vbeHeld_ = 0.0, vbcHeld_ = 0.0;  // v(b)-v(e) and v(b)-v(c) at the last accepted step
};

}  // namespace bsim
