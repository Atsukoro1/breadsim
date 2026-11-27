#pragma once

#include "bsim/board/connectivity.hpp"

namespace bsim {

// One hole on the board: either in a terminal strip (column a-j) or on a power rail.
struct HoleRef {
  bool onRail = false;
  Breadboard::Rail rail = Breadboard::Rail::TopPlus;
  char column = 'a';
  int row = 1;

  static HoleRef strip(char column, int row) { return {false, Breadboard::Rail::TopPlus, column, row}; }
  static HoleRef power(Breadboard::Rail rail, int row) { return {true, rail, 'a', row}; }

  bool operator==(const HoleRef& o) const {
    return onRail == o.onRail && row == o.row && (onRail ? rail == o.rail : column == o.column);
  }
};

}  // namespace bsim
