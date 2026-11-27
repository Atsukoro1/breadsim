// Everything that touches files: the component libraries read at start-up,
// the save slot, and whatever the player drops on the window.
#pragma once

#include <string>

#include "bsim/board/board_model.hpp"
#include "style.hpp"

class BenchFiles {
 public:
  BenchFiles(bsim::BoardModel& model, ui::Toast& toast) : model_(model), toast_(toast) {}

  // The save slot: a file beside where the app was started (in a browser, its storage).
  std::string slotPath = "breadsim-board.bsim";

  // Reads the Qucs component libraries in a directory into the catalog. Returns how many parts were read.
  int loadLibraries(const std::string& directory);

  void save();
  // Each returns true if the board was replaced, so the caller can forget its selection.
  bool load(bool quiet = false);
  bool open(const char* path);  // a saved board, or a SPICE / Qucs component library

 private:
  bool applyBoard(const std::string& text, const char* from);

  bsim::BoardModel& model_;
  ui::Toast& toast_;
};
