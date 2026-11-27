// What is drawn over the bench while playing: the hotbar, the battery gauge,
// the key reminders, notices, and the tags that float over parts.
#pragma once

#include <string>
#include <utility>
#include <vector>

#include <raylib.h>

#include "bsim/board/board_model.hpp"
#include "editor.hpp"
#include "gfx.hpp"
#include "part_pictures.hpp"
#include "style.hpp"

class Hud {
 public:
  Hud(const gfx::Renderer& g, const bsim::BoardModel& model, const Editor& editor, const PartPictures& pictures)
      : g_(g), model_(model), editor_(editor), pictures_(pictures) {}

  // Where the hotbar is, for hit-testing as well as drawing.
  Rectangle slotRect(int i) const;
  Rectangle hotbarRect() const;

  // Records the selected part's voltage and current for its trace. Call once per frame.
  void sample();

  void drawHotbar(bool highlightHover) const;
  void drawBattery() const;
  void drawCorner(bool showCurrent, bool soundOn, bool scopeOn) const;  // stats, top right, and key reminders beside the hotbar
  void drawNotices(const ui::Toast& toast) const;

  // The selected part's tag: pinned to the part in the scene, with its live figures.
  void drawSelectedTag(const Camera3D& camera) const;
  // Name tags: the part under the cursor, the hole while placing, or every part while Alt is held.
  void drawNameTags(const Camera3D& camera, bool mouseOverHud) const;

 private:
  using Readings = std::vector<std::pair<std::string, std::string>>;

  // Text over the scene always has a shadow, so it reads on any background.
  void label(const char* s, float x, float y, float size, Color c, bool heavy = false) const;
  std::string titleOf(const bsim::Part& p) const;
  Readings readingsOf(const bsim::Part& p) const;
  void drawTrace(Rectangle r) const;
  void drawToolGlyph(Tool tool, Rectangle slot) const;
  void drawNameTag(const bsim::Part& p, const Camera3D& camera, bool withCurrent) const;

  const gfx::Renderer& g_;
  const bsim::BoardModel& model_;
  const Editor& editor_;
  const PartPictures& pictures_;

  // The selected part's recent voltage [V] and current [mA].
  static constexpr int kHistory = 150;
  std::vector<float> historyV_, historyI_;
  int historyOf_ = -1;
};
