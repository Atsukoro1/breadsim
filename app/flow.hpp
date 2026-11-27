// Current, made visible: beads that travel along wires and parts in the
// direction of conventional current, faster for more current.
#pragma once

#include <unordered_map>
#include <vector>

#include <raylib.h>

#include "bsim/board/board_model.hpp"
#include "gfx.hpp"

class FlowBeads {
 public:
  // Moves the beads on by `seconds` and draws them. Call inside the 3D pass.
  void draw(gfx::Renderer& g, const bsim::BoardModel& model, float seconds);
  void clear() { phase_.clear(); }

 private:
  void along(gfx::Renderer& g, const std::vector<Vector3>& path, double amps, int key, float seconds, float spacing = 1.3f);

  std::unordered_map<int, float> phase_;  // where each path's beads are, in pitches
};
