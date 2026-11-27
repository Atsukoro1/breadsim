// The 3D picture of the bench: board, battery, parts, and the editor's markers.
#pragma once

#include <optional>

#include <raylib.h>

#include "bsim/board/board_model.hpp"
#include "editor.hpp"
#include "flow.hpp"
#include "gfx.hpp"

namespace scene {

struct Options {
  bool showCurrent = true;
  bool mouseOverHud = false;  // no hover markers under the hotbar or a menu
  bool dragging = false;      // a part is being dragged far enough to count
  float seconds = 0.0f;       // time since the last frame, for the current beads
  float soundLevel = 0.0f;    // how loud the bench is right now, 0..1
  bool showVoltage = false;   // colour every strip and wire by its voltage
  std::optional<bsim::HoleRef> probes[2];  // the scope's probes, if it is showing
};

// Call between BeginMode3D and EndMode3D.
void draw(gfx::Renderer& g, const bsim::BoardModel& model, const Editor& editor, const Camera3D& camera, FlowBeads& flow,
          const Options& options);

// Column letters and row numbers, printed on the board like the real thing. Call in 2D.
void drawBoardLabels(const gfx::Renderer& g, const bsim::BoardModel& model, const Camera3D& camera, float cameraDistance);

// The part number printed on top of each chip. Call in 2D.
void drawChipLabels(const gfx::Renderer& g, const bsim::BoardModel& model, const Camera3D& camera, float cameraDistance);

}  // namespace scene
