// The menu on Esc: a column of big buttons over a dimmed, paused bench.
#pragma once

#include <vector>

#include <raylib.h>

#include "gfx.hpp"

class PauseMenu {
 public:
  enum class Action { None, Resume, Save, Load, ShowExamples, ShowMain, LoadExample, ClearBench, ToggleCurrent, Quit };
  // What a click asks for. `example` is an index into bsim::examples(), for LoadExample.
  struct Choice {
    Action action = Action::None;
    int example = -1;
  };

  explicit PauseMenu(const gfx::Renderer& g) : g_(g) {}

  bool open = false;
  bool showingExamples = false;  // the second page: the list of examples
  void close() {
    open = false;
    showingExamples = false;
  }
  // The button under `mouse`, if any.
  Choice click(Vector2 mouse) const;
  // `showCurrent` is only here to label its button.
  void draw(bool showCurrent) const;

 private:
  struct Item {
    const char* label;
    const char* key;      // the shortcut, shown at the right
    Action action;
    int example = -1;
    const char* summary = "";  // shown under the list while the button is hovered
  };
  std::vector<Item> items(bool showCurrent) const;
  Rectangle rect(int i, int count) const;

  const gfx::Renderer& g_;
};
