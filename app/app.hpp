// The application: owns the bench and every piece of the interface, routes
// input to whichever of them should get it, and draws a frame.
#pragma once

#include <string>

#include <raylib.h>

#include "audio.hpp"
#include "bench_files.hpp"
#include "bsim/board/board_model.hpp"
#include "bsim/board/examples.hpp"
#include "camera.hpp"
#include "code_editor.hpp"
#include "editor.hpp"
#include "flow.hpp"
#include "gfx.hpp"
#include "hud.hpp"
#include "inventory.hpp"
#include "part_pictures.hpp"
#include "pause_menu.hpp"
#include "scope.hpp"
#include "style.hpp"

struct App {
  static constexpr int kBoardRows = 30;

  // ---- the bench ----
  bsim::BoardModel model{kBoardRows};
  Editor editor{model};

  // ---- how it is shown ----
  gfx::Renderer g;
  OrbitCamera camera;
  PartPictures pictures{g};
  FlowBeads flow;
  bool showCurrent = true;
  AudioOut audio;  // call audio.start() for it to be heard

  // ---- the interface ----
  ui::Toast toast;
  Hud hud{g, model, editor, pictures};
  Inventory inventory{g, model.catalog()};
  PauseMenu menu{g};
  Scope scope{g, model};      // O: probes on holes, traces and voltages
  CodeEditor code{g, model};  // E on a selected microcontroller
  BenchFiles files{model, toast};

  bool fixedStep = false;  // advance exactly 1/60 s per frame, whatever the real frame time
  bool wantsQuit = false;

  // Loads fonts and the component libraries from `assetsDirectory` and sets up the first bench.
  void start(const std::string& assetsDirectory);
  void loadExample(int index);  // an index into bsim::examples()
  void loadExample(const char* id) { loadExample(bsim::exampleIndex(id)); }
  // Call after the parts were replaced wholesale: drops the selection and restarts the beads.
  void boardReplaced();

  // One frame: input, simulation, drawing. `capture` saves the finished frame as an image.
  void frame(const char* capture = nullptr);

  // True where a click belongs to the interface, not the bench.
  bool mouseOverHud(Vector2 mouse) const;
  // A click on the hotbar, the inventory or the menu.
  void clickHud(Vector2 mouse);

 private:
  void handleKeys();
  void handleMouse();
  void act(PauseMenu::Choice choice);
  void draw(const char* capture);

  float dragged_ = 0.0f;     // how far the mouse has moved since the button went down, in pixels
  bool pressOnHud_ = false;  // that press started on the interface
  float frameSeconds_ = 1.0f / 60.0f;
};
