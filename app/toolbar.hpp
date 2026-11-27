// The bar across the top: the menus (File, Edit, View, Simulate, Examples),
// the three tools, the simulation's clock and controls, and the battery meter.
#pragma once

#include <string>
#include <vector>

#include <raylib.h>

#include "gfx.hpp"

class Toolbar {
 public:
  enum class Action {
    None, New, Open, Save, Quit, Undo, Redo, Duplicate, Flip, Remove, FindPart,
    Flow, Electrons, Voltage, PinLabels, Scope, Sound, Pause, Step, Speed, Example, Tool,
  };
  // What a click asks for. `arg` is the speed, the example or the tool (0 select, 1 wire, 2 erase).
  struct Choice {
    Action action = Action::None;
    int arg = -1;
  };

  // What the bar shows; filled in by the app each frame.
  struct State {
    bool paused = false;
    int speed = 0;
    double seconds = 0.0;  // simulated time
    bool canUndo = false, canRedo = false, hasSelection = false;
    bool flow = true, electrons = false, voltage = false, pinLabels = true, scope = false, sound = false;
    bool hasSound = false;  // something on the bench can make a noise
    int tool = 0;           // 0 select, 1 wire, 2 erase, 3 a part in hand
    double batteryAmps = 0.0;
  };

  static constexpr int kSpeeds = 3;
  static const char* speedLabel(int speed);

  explicit Toolbar(const gfx::Renderer& g) : g_(g) {}

  bool menuOpen() const { return open_ >= 0; }
  void closeMenu() { open_ = -1; }
  void openMenu(const char* title);
  // True where a click belongs to the bar: on it, or anywhere while a menu is down.
  bool captures(Vector2 mouse) const;
  Choice click(Vector2 mouse);
  void draw(const State& state);

 private:
  struct Item {
    std::string label;
    const char* key = "";
    Action action = Action::None;
    int arg = -1;
    bool checked = false, enabled = true, lineAbove = false;
  };
  struct Menu {
    const char* title;
    std::vector<Item> items;
    Rectangle r{};  // its title on the bar
  };
  struct Button {
    Action action;
    int arg;
    const char* label;  // empty for the drawn symbols
    const char* tip;
    Rectangle r{};
  };
  std::vector<Menu> menus() const;
  std::vector<Button> buttons() const;
  Rectangle dropRect(const Menu& menu) const;
  Rectangle itemRect(const Menu& menu, int i) const;

  const gfx::Renderer& g_;
  State state_;
  int open_ = -1;  // which menu is down
};
