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
#include "history.hpp"
#include "hud.hpp"
#include "inspector.hpp"
#include "inventory.hpp"
#include "part_pictures.hpp"
#include "scope.hpp"
#include "style.hpp"
#include "toolbar.hpp"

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
  bool showVoltage = false;  // V: strips and wires coloured by voltage
  bool pinLabels = true;     // L: each chip's and module's leg names, printed beside the legs

  // ---- the simulation's clock ----
  bool paused = false;       // P
  int speed = 0;             // an index into the speeds: full, a tenth, a hundredth
  const char* speedLabel() const;
  void setSpeed(int index);
  void stepOnce() { stepOnce_ = paused; }  // N, while paused: one millisecond

  // ---- undo ----
  History history{model};
  void undo();
  void redo();
  AudioOut audio;  // call audio.start() for it to be heard

  // ---- the interface ----
  ui::Toast toast;
  Toolbar toolbar{g};                       // the menu bar across the top
  Inventory inventory{g, model.catalog()};  // the parts, docked left
  Hud hud{g, model, editor};                // status bar, notices, floating tags
  Inspector inspector{g, model, editor, hud, pictures};  // the selected part, docked right
  Scope scope{g, model};      // O: probes on holes, traces and voltages
  CodeEditor code{g, model};  // E on a selected microcontroller
  BenchFiles files{model, toast};

  int lastDrawCalls = 0;     // in the last frame drawn, for measuring
  double lastFrameMs = 0.0;    // the last frame, all of it
  double lastSimMs = 0.0;      // of which the simulation
  double lastPresentMs = 0.0;  // and handing the picture to the screen (waiting for the GPU)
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
  // A click on the menu bar or the parts panel.
  void clickHud(Vector2 mouse);
  // What a menu item or a toolbar button asks for.
  void act(Toolbar::Choice choice);

 private:
  void handleKeys();
  void handleMouse();
  void act(Inspector::Choice choice);
  void takeInHand(const std::string& part);
  void draw(const char* capture);

  float dragged_ = 0.0f;     // how far the mouse has moved since the button went down, in pixels
  bool pressOnHud_ = false;  // that press started on the interface
  bool stepOnce_ = false;
  double stepCarry_ = 0.0;   // the fraction of a solver step left over, in slow motion
  float frameSeconds_ = 1.0f / 60.0f;
};
