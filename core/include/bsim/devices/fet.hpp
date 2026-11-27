#pragma once

#include "bsim/solver/component.hpp"

namespace bsim {

// Parameters are in the n-channel sense; a p-channel part is the same device
// with every voltage and current negated.
struct FetModel {
  bool pChannel = false;
  bool jfet = false;
  double vt0 = 2.0;      // threshold (MOSFET) or pinch-off (JFET, negative) [V]
  double beta = 0.05;    // MOSFET: KP·W/L; JFET: BETA  [A/V^2]
  double lambda = 0.0;   // channel-length modulation [1/V]
  double is = 1e-14;     // body diode (MOSFET) or gate junctions (JFET) [A]
  double n = 1.0;
  double rd = 0.0;       // series resistances, added by the board as resistors [ohm]
  double rs = 0.0;
  double cgs = 50e-12;   // gate capacitances [F]
  double cgd = 10e-12;
};

// Field-effect transistor: a MOSFET (square-law, level 1) or a JFET
// (Shichman-Hodges). current() is the drain current. The gate draws nothing
// here; a JFET's gate junctions and a MOSFET's body diode are separate Diodes.
class Fet : public Component {
 public:
  Fet(NodeId drain, NodeId gate, NodeId source, FetModel m = {});
  bool nonlinear() const override { return true; }
  void stamp(StampContext& ctx) override;
  void accept(const Solution& sol, double dt) override;
  double current(const Solution& sol) const override { return drainCurrent(sol); }
  double drainCurrent(const Solution& sol) const;  // into the drain

  NodeId d, g, s;

 private:
  // Channel current and its derivatives, in the n-channel sense.
  struct Channel {
    double id, gm, gds;
  };
  Channel channel(double vgs, double vds) const;  // either polarity of vds
  double sign() const { return m_.pChannel ? -1.0 : 1.0; }

  FetModel m_;
  double vgsLast_ = 0.0, vdsLast_ = 0.0;  // used in the previous iteration
  double vgsHeld_ = 0.0, vgdHeld_ = 0.0;  // v(g)-v(s) and v(g)-v(d) at the last accepted step
};

}  // namespace bsim
