// Current, made visible the way circuit simulators do it (Falstad, EveryCircuit, PhET): small dots
// riding along each wire and through each part, evenly spaced and all the same size, moving with
// the current. Their speed follows the logarithm of the current, so a microamp still creeps and an
// amp does not blur, and it is capped at less than half the spacing per frame so they never seem to
// run backwards. Below a microamp they fade; below a nanoamp there are none.
#pragma once

#include <unordered_map>
#include <vector>

#include <raylib.h>

#include "bsim/board/board_model.hpp"
#include "gfx.hpp"

class FlowBeads {
 public:
  // Conventional current (yellow dots, plus to minus) or electrons (cyan, the other way).
  bool electrons = false;

  // Moves the dots on by `seconds` and draws them, all in one batch. Call inside the 3D pass.
  void draw(const bsim::BoardModel& model, const Camera3D& camera, float seconds);
  void clear() { phase_.clear(); }
  ~FlowBeads();

  static constexpr float kSpacing = 1.5f;  // pitches between dots, about five wire widths

 private:
  void along(const std::vector<Vector3>& path, double amps, int key, float seconds, float spacing = kSpacing);
  void dot(Vector3 at, float alpha);

  std::unordered_map<int, float> phase_;  // where each path's dots are, in pitches
  Texture2D sprite_{};                    // a round dot with a dark rim, made on first use
  const Camera3D* camera_ = nullptr;
};
