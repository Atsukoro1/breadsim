#pragma once

#include <memory>
#include <utility>
#include <vector>

#include "bsim/components.hpp"

namespace bsim {

// Owns the parts and knows how many nodes there are. Node 0 is ground.
class Circuit {
 public:
  NodeId addNode() {
    ++revision_;
    return nodeCount_++;
  }
  void setNodeCount(int n) {
    nodeCount_ = n;
    ++revision_;
  }
  int nodeCount() const { return nodeCount_; }

  template <class T, class... Args>
  T& add(Args&&... args) {
    auto part = std::make_unique<T>(std::forward<Args>(args)...);
    T& ref = *part;
    parts_.push_back(std::move(part));
    ++revision_;
    return ref;
  }

  const std::vector<std::unique_ptr<Component>>& parts() const { return parts_; }
  unsigned revision() const { return revision_; }

 private:
  int nodeCount_ = 1;
  unsigned revision_ = 1;
  std::vector<std::unique_ptr<Component>> parts_;
};

enum class Status { Ok, Singular, NoConvergence };

struct SolveResult {
  Status status = Status::Ok;
  int iterations = 0;
  explicit operator bool() const { return status == Status::Ok; }
};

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
