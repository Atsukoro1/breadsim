#include "bsim/solver/mna.hpp"

#include <algorithm>
#include <cmath>

namespace bsim {

void MnaSystem::resize(int nodeCount, int branchCount) {
  nodes_ = nodeCount;
  n_ = nodeCount - 1 + branchCount;
  a_.assign(static_cast<size_t>(n_) * n_, 0.0);
  b_.assign(n_, 0.0);
}

void MnaSystem::clear() {
  std::fill(a_.begin(), a_.end(), 0.0);
  std::fill(b_.begin(), b_.end(), 0.0);
}

void MnaSystem::conductance(NodeId a, NodeId b, double g) {
  const int ra = nodeRow(a), rb = nodeRow(b);
  add(ra, ra, g);
  add(rb, rb, g);
  add(ra, rb, -g);
  add(rb, ra, -g);
}

void MnaSystem::current(NodeId a, NodeId b, double i) {
  addRhs(nodeRow(a), -i);
  addRhs(nodeRow(b), i);
}

void MnaSystem::voltageBranch(NodeId a, NodeId b, int branch) {
  const int ra = nodeRow(a), rb = nodeRow(b), br = branchRow(branch);
  add(ra, br, 1.0);
  add(rb, br, -1.0);
  add(br, ra, 1.0);
  add(br, rb, -1.0);
}

bool MnaSystem::solve(std::vector<double>& x) {
  const size_t n = static_cast<size_t>(n_);
  lu_ = a_;
  x = b_;
  auto at = [&](size_t r, size_t c) -> double& { return lu_[r * n + c]; };

  for (size_t k = 0; k < n; ++k) {
    size_t pivot = k;
    for (size_t r = k + 1; r < n; ++r)
      if (std::fabs(at(r, k)) > std::fabs(at(pivot, k))) pivot = r;
    if (std::fabs(at(pivot, k)) < 1e-18) return false;
    if (pivot != k) {
      for (size_t c = k; c < n; ++c) std::swap(at(k, c), at(pivot, c));
      std::swap(x[k], x[pivot]);
    }
    for (size_t r = k + 1; r < n; ++r) {
      const double f = at(r, k) / at(k, k);
      if (f == 0.0) continue;
      for (size_t c = k + 1; c < n; ++c) at(r, c) -= f * at(k, c);
      x[r] -= f * x[k];
    }
  }
  for (size_t k = n; k-- > 0;) {
    double s = x[k];
    for (size_t c = k + 1; c < n; ++c) s -= at(k, c) * x[c];
    x[k] = s / at(k, k);
    if (!std::isfinite(x[k])) return false;
  }
  return true;
}

}  // namespace bsim
