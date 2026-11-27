#pragma once

#include <vector>

#include "bsim/mna.hpp"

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

struct StampContext {
  MnaSystem& sys;
  const Solution& sol;   // current Newton iterate
  double dt;             // 0 means DC operating point
  bool limited = false;  // set by a part that clamped its voltage this iteration
};

class Component {
 public:
  virtual ~Component() = default;
  virtual int branchCount() const { return 0; }
  virtual bool nonlinear() const { return false; }
  virtual void stamp(StampContext& ctx) = 0;
  // Called once a solve is accepted, so parts with memory can update it.
  virtual void accept(const Solution&, double /*dt*/) {}
  // Current through the part from terminal a to terminal b.
  virtual double current(const Solution& sol) const = 0;
  void setBranch(int b) { branch_ = b; }

 protected:
  int branch_ = -1;
};

class TwoTerminal : public Component {
 public:
  TwoTerminal(NodeId a, NodeId b) : a(a), b(b) {}
  double voltage(const Solution& sol) const { return sol.v(a) - sol.v(b); }
  NodeId a, b;
};

class Resistor : public TwoTerminal {
 public:
  Resistor(NodeId a, NodeId b, double ohms) : TwoTerminal(a, b), ohms(ohms) {}
  void stamp(StampContext& ctx) override;
  double current(const Solution& sol) const override { return voltage(sol) / ohms; }
  double ohms;
};

// Carries its own current unknown, so a closed contact is a clean equation
// (v = r·i) instead of a huge conductance that would swamp tiny ones nearby.
class Switch : public TwoTerminal {
 public:
  static constexpr double kContactOhms = 1e-3;
  Switch(NodeId a, NodeId b, bool closed = false) : TwoTerminal(a, b), closed(closed) {}
  int branchCount() const override { return 1; }
  void stamp(StampContext& ctx) override;
  double current(const Solution& sol) const override { return sol.branch(branch_); }
  bool closed;
};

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

struct DiodeModel {
  double is = 1e-14;  // saturation current [A]
  double n = 1.0;     // emission coefficient
  double rs = 0.0;     // series resistance [ohm]; the Diode itself ignores it, the board adds a resistor
  static DiodeModel silicon() { return {1e-14, 1.0}; }
  static DiodeModel redLed() { return {1e-18, 2.0}; }
};

// a is the anode, b the cathode.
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

// Bipolar transistor, Ebers-Moll transport model. current() is the collector current.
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
  struct Currents {
    double ic, ib, gcbe, gcbc, gbbe, gbbc;
  };
  Currents evaluate(double vbe, double vbc) const;  // in the NPN sense
  BjtModel m_;
  double vtf_, vtr_, vcritF_, vcritR_;
  double vbeLast_ = 0.0, vbcLast_ = 0.0;  // junction voltages used in the previous iteration
  double vbeHeld_ = 0.0, vbcHeld_ = 0.0;  // v(b)-v(e) and v(b)-v(c) at the last accepted step
};

// Field-effect transistor: a MOSFET (square-law, level 1) or a JFET
// (Shichman-Hodges). Voltages are in the n-channel sense; a p-channel part is
// the same device with every voltage and current negated.
struct FetModel {
  bool pChannel = false;
  bool jfet = false;
  double vt0 = 2.0;      // threshold (MOSFET) or pinch-off (JFET, negative), n-channel sense [V]
  double beta = 0.05;    // MOSFET: KP·W/L; JFET: BETA  [A/V^2]
  double lambda = 0.0;   // channel-length modulation [1/V]
  double is = 1e-14;     // body diode (MOSFET) or gate junctions (JFET) [A]
  double n = 1.0;
  double rd = 0.0;       // series resistances, added by the board as resistors [ohm]
  double rs = 0.0;
  double cgs = 50e-12;   // gate capacitances [F]
  double cgd = 10e-12;
};

// current() is the drain current. The gate draws nothing here; a JFET's gate
// junctions and a MOSFET's body diode are separate Diode components.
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
  struct Channel {
    double id, gm, gds;
  };
  Channel channel(double vgs, double vds) const;  // n-channel sense, either polarity of vds
  FetModel m_;
  double vgsLast_ = 0.0, vdsLast_ = 0.0;  // used in the previous iteration
  double vgsHeld_ = 0.0, vgdHeld_ = 0.0;  // v(g)-v(s) and v(g)-v(d) at the last accepted step
};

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
  double vPrev_;
  double i_ = 0.0;
};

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
