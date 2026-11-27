#pragma once

#include <string>
#include <string_view>

#include "bsim/board/board_model.hpp"

namespace bsim {

// A board as text: one line per part, readable and diff-friendly.
//
//   breadsim-board 1
//   wire a=T+5 b=a5
//   part model=Resistor a=e5 b=e10 value=470
//   part model=Switch a=e11 b=f11 closed=1
//
// Holes are a column and row ("c12") or a rail and row ("T+5", "B-29").
std::string saveBoard(const BoardModel& board);

struct LoadResult {
  bool ok = false;      // the text was a board file
  int placed = 0;       // parts put on the board
  int skipped = 0;      // lines that could not be placed (unknown model, bad hole, hole taken)
  std::string error;    // why ok is false
};

// Replaces what is on the board. Capacitors start discharged; burnt parts come back whole.
LoadResult loadBoard(BoardModel& board, std::string_view text);

std::string holeToText(const HoleRef& h);
bool holeFromText(std::string_view text, HoleRef& out);

}  // namespace bsim
