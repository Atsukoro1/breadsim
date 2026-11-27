#pragma once

#include <vector>

#include "bsim/solver/circuit.hpp"

namespace bsim {

enum class Status { Ok, Singular, NoConvergence };

struct SolveResult {
  Status status = Status::Ok;
  int iterations = 0;
  explicit operator bool() const { return status == Status::Ok; }
};

// Solves a Circuit: Newton-Raphson on the MNA equations, one step at a time.
class Simulator {
 public:
  struct Options {
    int maxIterations = 100;
    double voltageTol = 1e-6;  // volts
    double currentTol = 1e-9;  // amps
    double relTol = 1e-6;
    double gmin = 1e-12;  // leak from every node to ground; keeps floating nodes solvable
  };

  explicit Simulator(Circuit& circuit) : circuit_(circuit) {}

  // DC operating point: capacitors open, inductors shorted. Becomes the
  // starting state for step().
  SolveResult solveDC();
  // Advances time by dt. On failure the state and time are left unchanged.
  SolveResult step(double dt);

  double voltage(NodeId n) const { return sol_.v(n); }
  double current(const Component& c) const { return c.current(sol_); }
  const Solution& solution() const { return sol_; }
  double time() const { return time_; }

  Options options;

 private:
  void layout();
  SolveResult solve(double dt);

  Circuit& circuit_;
  MnaSystem sys_;
  Solution sol_;
  std::vector<double> next_;
  unsigned seenRevision_ = 0;
  bool anyNonlinear_ = false;
  double time_ = 0.0;
};

}  // namespace bsim
