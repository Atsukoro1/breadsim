#pragma once

#include "bsim/solver/component.hpp"

namespace bsim {

// A linear voltage regulator (a 7805, the regulator on an Arduino board). OUT is held
// at `volts` while IN is at least `dropout` above that; below, OUT follows IN minus the
// dropout. It only ever delivers current: when OUT is held higher from outside it lets go.
// What it delivers at OUT it takes in at IN, and it draws a little for itself.
class Regulator : public Component {
 public:
  struct Model {
    double volts = 5.0;
    double dropout = 2.0;
    double outputOhms = 0.2;        // how much OUT sags per amp
    double quiescentOhms = 2000.0;  // IN to ground, its own consumption; 0 for none
  };

  Regulator(NodeId in, NodeId out, NodeId ground, Model model);
  int branchCount() const override { return 1; }
  bool nonlinear() const override { return true; }  // which of its three states it is in depends on the answer
  void stamp(StampContext& ctx) override;
  void accept(const Solution& sol, double dt) override;
  double current(const Solution& sol) const override { return sol.branch(branch_); }  // delivered at OUT

  enum class Mode { Off, Regulating, Dropout };
  Mode mode() const { return mode_; }
  double outputVolts() const { return out_; }  // at the last accepted step, above its ground

 private:
  Mode wanted(const StampContext& ctx) const;

  NodeId inNode_, outNode_, ground_;
  Model model_;
  Mode mode_ = Mode::Off;
  int flips_ = 0;     // state changes during the step being solved, so that it cannot dither for ever
  double out_ = 0.0;
};

}  // namespace bsim
