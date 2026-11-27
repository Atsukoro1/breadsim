#pragma once

#include <memory>
#include <utility>
#include <vector>

#include "bsim/solver/component.hpp"

namespace bsim {

// Owns the components and knows how many nodes there are. Node 0 is ground.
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
  // Changes whenever the topology does, so a simulator knows to lay itself out again.
  unsigned revision() const { return revision_; }

 private:
  int nodeCount_ = 1;
  unsigned revision_ = 1;
  std::vector<std::unique_ptr<Component>> parts_;
};

}  // namespace bsim
