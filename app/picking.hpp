// From a position on screen to what is there on the bench.
#pragma once

#include <optional>
#include <vector>

#include <raylib.h>

#include "bsim/board/board_model.hpp"

namespace pick {

struct Hit {
  int id = -1;     // part id, or -1 for nothing
  float t = 0.5f;  // where along the part: 0 at leg a, 1 at leg b
};

// Where a screen position lands on the board's top face, as (x, z).
std::optional<Vector2> planeAt(const Camera3D& camera, Vector2 screen);
std::optional<bsim::HoleRef> holeAt(const bsim::BoardModel& model, const Camera3D& camera, Vector2 screen);

// Points along a part's body, used to test whether a click hit it.
std::vector<Vector3> outline(const bsim::Part& part);
// The highest point of a part, where a floating tag is anchored.
Vector3 crown(const bsim::Part& part);

// The part under a screen position (nearest to the camera).
Hit hitAt(const bsim::BoardModel& model, const Camera3D& camera, Vector2 screen);

}  // namespace pick
