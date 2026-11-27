#include "bsim/solver/mna.hpp"

#include <algorithm>
#include <cmath>

namespace bsim {

namespace {
// A pivot smaller than this share of the largest entry below it is not trusted: the plan is redone.
constexpr double kPivotShare = 1e-3;
}

void MnaSystem::resize(int nodeCount, int branchCount) {
  nodes_ = nodeCount;
  n_ = nodeCount - 1 + branchCount;
  const size_t cells = static_cast<size_t>(n_) * n_;
  a_.assign(cells, 0.0);
  lu_.assign(cells, 0.0);
  used_.assign(cells, 0);
  touched_.clear();
  b_.assign(n_, 0.0);
  planned_ = false;
}

void MnaSystem::clear() {
  for (size_t i : touched_) a_[i] = 0.0;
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

bool MnaSystem::plan() {
  const size_t n = static_cast<size_t>(n_);
  ++plans_;
  // A dense elimination with partial pivoting, on the values as they are now, decides the row order.
  std::vector<double> m(a_);
  std::vector<int> rows(n);
  for (size_t i = 0; i < n; ++i) rows[i] = int(i);
  for (size_t k = 0; k < n; ++k) {
    size_t pivot = k;
    for (size_t r = k + 1; r < n; ++r)
      if (std::fabs(m[r * n + k]) > std::fabs(m[pivot * n + k])) pivot = r;
    if (std::fabs(m[pivot * n + k]) < 1e-18) return false;
    if (pivot != k) {
      std::swap_ranges(m.begin() + long(k * n), m.begin() + long(k * n + n), m.begin() + long(pivot * n));
      std::swap(rows[k], rows[pivot]);
    }
    for (size_t r = k + 1; r < n; ++r) {
      const double f = m[r * n + k] / m[k * n + k];
      if (f != 0.0)
        for (size_t c = k + 1; c < n; ++c) m[r * n + c] -= f * m[k * n + c];
    }
  }
  // Then the same elimination on which entries can be nonzero at all (ever written, or filled in),
  // so that values which happen to be zero today still have a place tomorrow.
  std::vector<char> shape(n * n);
  for (size_t k = 0; k < n; ++k)
    for (size_t c = 0; c < n; ++c) shape[k * n + c] = used_[size_t(rows[k]) * n + c];
  below_.assign(n, {});
  right_.assign(n, {});
  for (size_t k = 0; k < n; ++k) {
    for (size_t c = k + 1; c < n; ++c)
      if (shape[k * n + c]) right_[k].push_back(int(c));
    for (size_t r = k + 1; r < n; ++r) {
      if (!shape[r * n + k]) continue;
      below_[k].push_back(int(r));
      for (int c : right_[k]) shape[r * n + size_t(c)] = 1;
    }
  }
  cells_.assign(n, {});
  for (size_t k = 0; k < n; ++k)
    for (size_t col = 0; col < n; ++col)
      if (shape[k * n + col]) cells_[k].push_back(int(col));
  order_ = rows;
  planned_ = true;
  return true;
}

bool MnaSystem::factor(std::vector<double>& x) {
  const size_t n = static_cast<size_t>(n_);
  // Rows in plan order. Only entries the plan knows about are ever read, so only those are copied
  // (fill-in places come across as the zeros they start as).
  for (size_t k = 0; k < n; ++k) {
    const double* from = &a_[size_t(order_[k]) * n];
    double* to = &lu_[k * n];
    for (int col : cells_[k]) to[col] = from[col];
    x[k] = b_[size_t(order_[k])];
  }
  for (size_t k = 0; k < n; ++k) {
    const double* pivotRow = &lu_[k * n];
    const double pivot = pivotRow[k];
    double largest = std::fabs(pivot);
    for (int r : below_[k]) largest = std::max(largest, std::fabs(lu_[size_t(r) * n + k]));
    if (largest < 1e-18 || std::fabs(pivot) < kPivotShare * largest) return false;
    for (int r : below_[k]) {
      double* row = &lu_[size_t(r) * n];
      const double f = row[k] / pivot;
      if (f == 0.0) continue;
      for (int c : right_[k]) row[c] -= f * pivotRow[c];
      x[size_t(r)] -= f * x[k];
    }
  }
  for (size_t k = n; k-- > 0;) {
    double s = x[k];
    const double* row = &lu_[k * n];
    for (int c : right_[k]) s -= row[c] * x[size_t(c)];
    x[k] = s / row[k];
    if (!std::isfinite(x[k])) return false;
  }
  return true;
}

bool MnaSystem::solve(std::vector<double>& x) {
  x.resize(static_cast<size_t>(n_));
  if (planned_ && factor(x)) return true;
  // No plan yet, the matrix gained an entry, or a pivot went bad for these values: plan again.
  return plan() && factor(x);
}

}  // namespace bsim
