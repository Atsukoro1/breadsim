#pragma once

#include <cstddef>
#include <vector>

namespace bsim {

using NodeId = int;
inline constexpr NodeId kGround = 0;

// The linear system A·x = b of Modified Nodal Analysis.
// Unknowns: voltages of nodes 1..N-1, then one current per branch.
// Rows for nodes are KCL (currents leaving the node sum to zero).
//
// A circuit's matrix has the same handful of entries every time it is stamped; only their values
// change. So the system remembers which entries have ever been written, works out once in what
// order to eliminate and where fill-in appears, and then each solve only touches those entries.
// The plan is redone when a new entry appears (a switch closing, say) or when its pivots stop
// being safe for the current values.
class MnaSystem {
 public:
  void resize(int nodeCount, int branchCount);
  void clear();
  int size() const { return n_; }
  int nodeRow(NodeId n) const { return n - 1; }  // -1 for ground
  int branchRow(int branch) const { return nodes_ - 1 + branch; }

  // Raw access; a negative row or column (ground) is ignored.
  void add(int row, int col, double v) {
    if (row < 0 || col < 0) return;
    const size_t i = static_cast<size_t>(row) * n_ + col;
    if (!used_[i]) {
      used_[i] = 1;
      touched_.push_back(i);
      planned_ = false;
    }
    a_[i] += v;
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
  int plans() const { return plans_; }  // how many times the elimination order was worked out

 private:
  bool plan();          // chooses the row order by partial pivoting and finds the fill-in
  bool factor(std::vector<double>& x);  // eliminates along the plan; false if a pivot is no longer safe

  int nodes_ = 1;
  int n_ = 0;
  std::vector<double> a_, b_, lu_;
  std::vector<char> used_;       // entries ever written
  std::vector<size_t> touched_;  // their indices, for clearing
  bool planned_ = false;
  int plans_ = 0;
  std::vector<int> order_;                          // the row of A that becomes row k
  std::vector<std::vector<int>> below_, right_;     // per step k: rows under the pivot and columns right of it that are not zero
  std::vector<std::vector<int>> cells_;             // per row k (in plan order): every column the elimination reads or writes
};

}  // namespace bsim
