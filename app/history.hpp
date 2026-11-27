// Undo and redo for the bench. It watches the board's revision number and
// keeps the board, as saved text, from before each change.
#pragma once

#include <string>
#include <vector>

#include <raylib.h>

#include "bsim/board/board_model.hpp"
#include "bsim/board/storage.hpp"

class History {
 public:
  explicit History(bsim::BoardModel& model) : model_(model) {}

  // Forgets everything and takes the board as it is now for the starting point.
  void reset() {
    undo_.clear();
    redo_.clear();
    current_ = bsim::saveBoard(model_);
    seen_ = model_.revision();
  }

  // Call once a frame: notices that the board changed and remembers how it was.
  void watch() {
    if (model_.revision() == seen_) return;
    seen_ = model_.revision();
    std::string now = bsim::saveBoard(model_);
    if (now == current_) return;
    // Changes in quick succession (stepping a value with a held key) undo as one.
    if (undo_.empty() || GetTime() - changedAt_ > kBurstSeconds) undo_.push_back(std::move(current_));
    if (undo_.size() > kDepth) undo_.erase(undo_.begin());
    redo_.clear();
    current_ = std::move(now);
    changedAt_ = GetTime();
  }

  bool canUndo() const { return !undo_.empty(); }
  bool canRedo() const { return !redo_.empty(); }
  // Each returns true if the board was replaced. Capacitors start discharged and programs from the top.
  bool undo() { return swap(undo_, redo_); }
  bool redo() { return swap(redo_, undo_); }

 private:
  static constexpr size_t kDepth = 200;
  static constexpr double kBurstSeconds = 0.4;

  bool swap(std::vector<std::string>& from, std::vector<std::string>& to) {
    watch();
    if (from.empty()) return false;
    to.push_back(std::move(current_));
    current_ = std::move(from.back());
    from.pop_back();
    bsim::loadBoard(model_, current_);
    seen_ = model_.revision();
    changedAt_ = -10.0;
    return true;
  }

  bsim::BoardModel& model_;
  std::vector<std::string> undo_, redo_;
  std::string current_;
  unsigned seen_ = 0;
  double changedAt_ = -10.0;
};
