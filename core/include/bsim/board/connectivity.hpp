#pragma once

#include <vector>

#include "bsim/solver/mna.hpp"

namespace bsim {

// Turns physical placement into circuit nodes. A "site" is anything a pin can
// touch: a breadboard strip, a loose wire end, a part's pin. Joined sites
// become one node.
class Connectivity {
 public:
  int addSite();
  void join(int a, int b);
  void setGround(int site) { ground_ = site; }

  // Call after all joins. Without setGround, site 0 is the reference.
  void resolve();
  int nodeCount() const { return nodeCount_; }
  NodeId node(int site) const { return nodeOf_[find(site)]; }

 private:
  int find(int s) const;
  mutable std::vector<int> parent_;
  std::vector<NodeId> nodeOf_;
  int ground_ = 0;
  int nodeCount_ = 1;
};

// A solderless breadboard: rows of five holes joined on each side of the
// centre gap (columns a-e and f-j), plus four power rails.
class Breadboard {
 public:
  enum class Rail { TopPlus, TopMinus, BottomPlus, BottomMinus };

  explicit Breadboard(Connectivity& conn, int rows = 63);
  int rows() const { return rows_; }
  // Site of the strip under a hole, e.g. hole('c', 12). -1 if there is no such hole.
  int hole(char column, int row) const;
  int rail(Rail r) const { return firstSite_ + static_cast<int>(r); }

 private:
  int rows_;
  int firstSite_;
};

}  // namespace bsim
