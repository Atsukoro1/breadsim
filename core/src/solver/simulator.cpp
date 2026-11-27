#include "bsim/solver/simulator.hpp"

#include <cmath>

namespace bsim {

void Simulator::layout() {
  if (seenRevision_ == circuit_.revision()) return;
  seenRevision_ = circuit_.revision();

  int branches = 0;
  anyNonlinear_ = false;
  for (const auto& part : circuit_.parts()) {
    part->setBranch(branches);
    branches += part->branchCount();
    anyNonlinear_ = anyNonlinear_ || part->nonlinear();
  }
  sys_.resize(circuit_.nodeCount(), branches);
  sol_.nodeCount = circuit_.nodeCount();
  if (static_cast<int>(sol_.x.size()) != sys_.size()) sol_.x.assign(sys_.size(), 0.0);
}

SolveResult Simulator::solve(double dt) {
  layout();
  SolveResult result;
  Solution iterate = sol_;

  for (int it = 1; it <= options.maxIterations; ++it) {
    result.iterations = it;
    sys_.clear();
    StampContext ctx{sys_, iterate, dt};
    for (const auto& part : circuit_.parts()) part->stamp(ctx);
    for (int row = 0; row < circuit_.nodeCount() - 1; ++row) sys_.add(row, row, options.gmin);

    if (!sys_.solve(next_)) {
      result.status = Status::Singular;
      return result;
    }

    bool converged = !ctx.limited;
    const size_t voltages = static_cast<size_t>(circuit_.nodeCount() - 1);
    for (size_t i = 0; converged && i < next_.size(); ++i) {
      const double abs = i < voltages ? options.voltageTol : options.currentTol;
      const double tol = abs + options.relTol * std::fabs(next_[i]);
      converged = std::fabs(next_[i] - iterate.x[i]) <= tol;
    }
    iterate.x.swap(next_);

    // A linear circuit is exact after one solve.
    if (!anyNonlinear_ || converged) {
      sol_ = std::move(iterate);
      for (const auto& part : circuit_.parts()) part->accept(sol_, dt);
      return result;
    }
  }
  result.status = Status::NoConvergence;
  return result;
}

SolveResult Simulator::solveDC() { return solve(0.0); }

SolveResult Simulator::step(double dt) {
  SolveResult r = solve(dt);
  if (r) time_ += dt;
  return r;
}

}  // namespace bsim
