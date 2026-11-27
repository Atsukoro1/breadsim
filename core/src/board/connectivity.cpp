#include "bsim/board/connectivity.hpp"

namespace bsim {

int Connectivity::addSite() {
  parent_.push_back(static_cast<int>(parent_.size()));
  return parent_.back();
}

int Connectivity::find(int s) const {
  while (parent_[s] != s) {
    parent_[s] = parent_[parent_[s]];
    s = parent_[s];
  }
  return s;
}

void Connectivity::join(int a, int b) { parent_[find(a)] = find(b); }

void Connectivity::resolve() {
  nodeOf_.assign(parent_.size(), -1);
  nodeCount_ = 1;
  if (parent_.empty()) return;
  nodeOf_[find(ground_)] = kGround;
  for (int s = 0; s < static_cast<int>(parent_.size()); ++s) {
    const int root = find(s);
    if (nodeOf_[root] < 0) nodeOf_[root] = nodeCount_++;
  }
}

Breadboard::Breadboard(Connectivity& conn, int rows) : rows_(rows) {
  firstSite_ = conn.addSite();  // four rails, then two strips per row
  for (int i = 1; i < 4 + 2 * rows; ++i) conn.addSite();
}

int Breadboard::hole(char column, int row) const {
  if (row < 1 || row > rows_ || column < 'a' || column > 'j') return -1;
  const int side = column <= 'e' ? 0 : 1;
  return firstSite_ + 4 + 2 * (row - 1) + side;
}

}  // namespace bsim
