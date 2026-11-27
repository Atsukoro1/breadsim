// What is drawn over the bench and around it besides the panels: the status
// bar, notices, the tags that float over parts, and what a part says about itself.
#pragma once

#include <string>
#include <utility>
#include <vector>

#include <raylib.h>

#include "bsim/board/board_model.hpp"
#include "editor.hpp"
#include "gfx.hpp"
#include "style.hpp"

class Hud {
 public:
  Hud(const gfx::Renderer& g, const bsim::BoardModel& model, const Editor& editor) : g_(g), model_(model), editor_(editor) {}

  // The bar along the bottom: the tool in hand and its hint, the hole under the cursor, counts.
  void drawStatus(const Camera3D& camera, bool mouseOverHud) const;
  // Warnings and messages, at the top of the bench view.
  void drawNotices(const ui::Toast& toast) const;
  // A warning badge over every part that has burnt out.
  void drawWarnings(const Camera3D& camera) const;
  // The colour scale of the voltage view, in a corner of the bench view.
  void drawVoltageScale() const;
  // The view controls floating in the top-right corner of the bench view: reset, and look from above.
  static constexpr int kViewButtons = 2;
  static Rectangle viewButton(int i);
  static int viewButtonAt(Vector2 mouse);  // -1 for none
  void drawViewButtons() const;
  // What the moving dots mean, in a corner of the bench view (above the voltage scale if that is showing).
  void drawFlowLegend(bool electrons, bool aboveScale) const;
  bool showVoltage = false;  // hovering a hole then names its voltage

  // Name tags: the part under the cursor, the hole while placing, or every part while Alt is held.
  void drawNameTags(const Camera3D& camera, bool mouseOverHud) const;

  // A part's name with its value, and its live figures as (name, value) lines.
  using Readings = std::vector<std::pair<std::string, std::string>>;
  std::string titleOf(const bsim::Part& p) const;
  // What the tooltip over a hole says: its name, the legs its strip joins, its voltage.
  std::string holeText(const bsim::HoleRef& hole) const;
  Readings readingsOf(const bsim::Part& p) const;

 private:
  // Text over the scene always has a shadow, so it reads on any background.
  void label(const char* s, float x, float y, float size, Color c, bool heavy = false) const;
  void drawNameTag(const bsim::Part& p, const Camera3D& camera, bool withCurrent) const;
  // The leg of a chip or transistor under the mouse: its number, name and voltage. False if there is none.
  bool drawPinTag(const bsim::Part& p, const Camera3D& camera, Vector2 mouse) const;
  void cursorTag(const std::string& s, Vector2 mouse) const;
  void holeTag(const bsim::HoleRef& hole, Vector2 mouse) const;

  const gfx::Renderer& g_;
  const bsim::BoardModel& model_;
  const Editor& editor_;
};
