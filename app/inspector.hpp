// The inspector, docked at the right: the selected part's properties with the
// controls that change them, its live readings and a small trace. With nothing
// selected it describes what is in hand, or the bench.
#pragma once

#include <string>
#include <vector>

#include <raylib.h>

#include "bsim/board/board_model.hpp"
#include "editor.hpp"
#include "gfx.hpp"
#include "hud.hpp"
#include "part_pictures.hpp"

class Inspector {
 public:
  enum class Action { None, ValueDown, ValueUp, TypeValue, Colour, Flip, Duplicate, Remove, Program, SwapLegs, Toggle, Position };
  // What a press asks for. `arg` is the colour; `amount` the slider's new position, 0 to 1.
  struct Choice {
    Action action = Action::None;
    int arg = 0;
    float amount = 0.0f;
  };

  Inspector(const gfx::Renderer& g, const bsim::BoardModel& model, const Editor& editor, const Hud& hud, const PartPictures& pictures)
      : g_(g), model_(model), editor_(editor), hud_(hud), pictures_(pictures) {}

  // Records the selected part's voltage and current for its trace. Call once per frame.
  void sample();

  Choice press(Vector2 mouse);  // the mouse button went down on the panel
  Choice drag(Vector2 mouse);   // it is still down: only a slider follows it
  void release() { sliding_ = false; }
  void draw();

 private:
  struct Widget {
    enum class Kind { Heading, Text, Row, Stepper, Slider, Swatches, Button, Trace };
    Kind kind;
    Rectangle r;
    std::string a, b;  // label and value, as the kind needs
    Action action = Action::None;
    bool wide = false;  // a row whose two halves are both left-aligned (chip pins)
  };
  std::vector<Widget> layout() const;
  void selectionWidgets(const bsim::Part& p, std::vector<Widget>& out, float& y) const;
  void drawTrace(Rectangle r) const;

  const gfx::Renderer& g_;
  const bsim::BoardModel& model_;
  const Editor& editor_;
  const Hud& hud_;
  const PartPictures& pictures_;
  bool sliding_ = false;
  Rectangle slider_{};

  // The selected part's recent voltage [V] and current [mA].
  static constexpr int kHistory = 180;
  std::vector<float> historyV_, historyI_;
  int historyOf_ = -1;
};
