#pragma once

#include <vector>

namespace bsim {

using NodeId = int;
inline constexpr NodeId kGround = 0;

// The linear system A·x = b of Modified Nodal Analysis.
// Unknowns: voltages of nodes 1..N-1, then one current per branch.
// Rows for nodes are KCL (currents leaving the node sum to zero).
class MnaSystem {
 public:
  void resize(int nodeCount, int branchCount);
  void clear();
  int size() const { return n_; }

  int nodeRow(NodeId n) const { return n - 1; }  // -1 for ground
  int branchRow(int branch) const { return nodes_ - 1 + branch; }

  // Raw access; a negative row or column (ground) is ignored.
  void add(int row, int col, double v) {
    if (row >= 0 && col >= 0) a_[static_cast<size_t>(row) * n_ + col] += v;
  }
  void addRhs(int row, double v) {
    if (row >= 0) b_[row] += v;
  }

  // Conductance g between nodes a and b.
  void conductance(NodeId a, NodeId b, double g);
  // A fixed current i flowing from a to b through the element.
  void current(NodeId a, NodeId b, double i);
  // Couples a branch current (flowing a -> b through the element) into KCL
  // and puts v(a) - v(b) on the branch row. The caller completes that row.
  void voltageBranch(NodeId a, NodeId b, int branch);

  // Solves into x. Returns false if the matrix is singular.
  bool solve(std::vector<double>& x);

 private:
  int nodes_ = 1;
  int n_ = 0;
  std::vector<double> a_, b_, lu_;
};

}  // namespace bsim
