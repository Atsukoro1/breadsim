#include "app.hpp"

#include <algorithm>
#include <cmath>

#include <rlgl.h>

#include "bsim/board/examples.hpp"
#include "scene.hpp"

using namespace bsim;

namespace {
constexpr double kTimeStep = 100e-6;      // seconds of simulated time per solver step
constexpr int kMaxStepsPerFrame = 400;
constexpr float kDragThreshold = 5.0f;    // pixels of mouse travel before a press becomes a drag
}  // namespace

void App::start(const std::string& assetsDirectory) {
  g.load((assetsDirectory + "/DejaVuSans.ttf").c_str(), (assetsDirectory + "/DejaVuSans-Bold.ttf").c_str(),
         (assetsDirectory + "/DejaVuSansMono.ttf").c_str());
  const int library = files.loadLibraries(assetsDirectory + "/library");
  loadExample("counter");  // a 555, a 4026 and a display
  pictures.ensure(model.catalog());
  if (library > 0) toast.say(TextFormat("%d parts in the inventory.  Press Tab", int(model.catalog().entries().size())));
}

void App::loadExample(int index) {
  if (index < 0 || index >= int(examples().size())) return;
  examples()[index].build(model);
  boardReplaced();
}

void App::boardReplaced() {
  code.open = false;  // without uploading: its chip may be gone
  editor.reset();
  flow.clear();
}

// ---- input ------------------------------------------------------------------

bool App::mouseOverHud(Vector2 mouse) const {
  return menu.open || inventory.open || code.open || (scope.open && CheckCollisionPointRec(mouse, scope.rect())) || CheckCollisionPointRec(mouse, hud.hotbarRect());
}

void App::act(PauseMenu::Choice choice) {
  using A = PauseMenu::Action;
  switch (choice.action) {
    // These keep the menu open.
    case A::None: return;  // a click between buttons
    case A::ToggleCurrent: showCurrent = !showCurrent; return;
    case A::ShowExamples: menu.showingExamples = true; return;
    case A::ShowMain: menu.showingExamples = false; return;
    // The rest do their thing and close it.
    case A::Resume: break;
    case A::Save: files.save(); break;
    case A::Load:
      if (files.load()) boardReplaced();
      break;
    case A::LoadExample: loadExample(choice.example); break;
    case A::ClearBench:
      model.clear();
      boardReplaced();
      break;
    case A::Quit: wantsQuit = true; break;
  }
  menu.close();
}

void App::clickHud(Vector2 mouse) {
  if (code.open) {
    code.click(mouse);
    return;
  }
  if (menu.open) {
    act(menu.click(mouse));
    return;
  }
  if (inventory.open) {
    std::string part;
    switch (inventory.click(mouse, part)) {
      case Inventory::Click::ChosePart:
        editor.equip(part);
        inventory.setOpen(false);
        return;
      case Inventory::Click::ChoseTab: return;
      case Inventory::Click::Outside:
        if (!CheckCollisionPointRec(mouse, hud.hotbarRect())) {
          inventory.setOpen(false);
          return;
        }
        break;  // a click on the hotbar still picks a slot
      case Inventory::Click::Nothing: break;
    }
  }
  for (int i = 0; i < Editor::kSlots; ++i)
    if (CheckCollisionPointRec(mouse, hud.slotRect(i))) editor.selectSlot(i);
}

void App::handleKeys() {
  if (IsKeyPressed(KEY_F5)) files.save();
  if (IsKeyPressed(KEY_F9) && files.load()) boardReplaced();
  if (IsKeyPressed(KEY_TAB) && !code.open) {
    inventory.setOpen(!inventory.open);
    if (inventory.open) menu.close();
  }

  if (code.open) {
    code.handleKeys();  // every key is text
  } else if (inventory.open) {
    inventory.handleKeys();  // typing filters the parts
    if (IsKeyPressed(KEY_ESCAPE)) inventory.setOpen(false);
  } else if (menu.open) {
    if (IsKeyPressed(KEY_ESCAPE)) {  // back out of the examples page first, then out of the menu
      if (menu.showingExamples) menu.showingExamples = false;
      else menu.close();
    }
    if (IsKeyPressed(KEY_C)) showCurrent = !showCurrent;
  } else {
    for (int i = 0; i < 9; ++i)
      if (IsKeyPressed(KEY_ONE + i)) editor.selectSlot(i);
    if (IsKeyPressed(KEY_ZERO)) editor.selectSlot(9);
    if (IsKeyPressed(KEY_C)) showCurrent = !showCurrent;
    if (IsKeyPressed(KEY_DELETE) || IsKeyPressed(KEY_BACKSPACE)) editor.removeSelected();
    if (IsKeyPressed(KEY_LEFT_BRACKET)) editor.nudge(-1);
    if (IsKeyPressed(KEY_RIGHT_BRACKET)) editor.nudge(+1);
    if (IsKeyPressed(KEY_SPACE)) editor.switchKeyDown();
    if (IsKeyPressed(KEY_M)) audio.muted = !audio.muted;
    if (IsKeyPressed(KEY_O)) scope.open = !scope.open;
    if (scope.open) scope.handleKeys();
    if (IsKeyPressed(KEY_E)) code.show(editor.selected);
    if (IsKeyPressed(KEY_R)) model.cyclePinout(editor.selected);  // only a transistor has legs to re-order  // only a microcontroller has a program to open
    // Esc backs out one step at a time; with nothing left to back out of, it opens the menu.
    if (IsKeyPressed(KEY_ESCAPE) && !editor.cancel()) menu.open = true;
    if (IsMouseButtonPressed(MOUSE_BUTTON_RIGHT)) {
      if (editor.first) editor.first.reset();
      else editor.selectSlot(0);
    }
  }

  if (IsKeyReleased(KEY_SPACE)) editor.switchKeyUp();  // even if a menu opened meanwhile: never leave a button stuck down

  if (IsFileDropped()) {
    const FilePathList dropped = LoadDroppedFiles();
    for (unsigned i = 0; i < dropped.count; ++i)
      if (files.open(dropped.paths[i])) boardReplaced();
    UnloadDroppedFiles(dropped);
  }
}

void App::handleMouse() {
  const Vector2 mouse = GetMousePosition();
  const Camera3D view = camera.view();

  if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
    dragged_ = 0.0f;
    pressOnHud_ = mouseOverHud(mouse);
    editor.dragId = -1;
    // With the hand: a push button is held down, anything else may be dragged.
    if (!pressOnHud_ && editor.tool == Tool::Select && !editor.pressButtonAt(view, mouse)) editor.beginDrag(view, mouse);
  }
  if (IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
    const Vector2 delta = GetMouseDelta();
    dragged_ += std::fabs(delta.x) + std::fabs(delta.y);
    // Dragging empty bench turns the view; dragging a part moves it (see the release below).
    if (!pressOnHud_ && dragged_ >= kDragThreshold && editor.dragId < 0 && !editor.holdingButton()) camera.orbit(delta);
  }
  if (!mouseOverHud(mouse)) camera.zoom(GetMouseWheelMove());

  if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
    const bool wasDrag = dragged_ >= kDragThreshold && !pressOnHud_;
    if (editor.holdingButton()) {
      editor.releaseButton();  // that press was the button being worked: not a click, not a drag
    } else if (wasDrag) {
      if (editor.dragId >= 0) editor.endDrag(view, mouse);
    } else if (pressOnHud_) {
      clickHud(mouse);
    } else if (editor.tool == Tool::Select && scope.clickBench(view, mouse)) {
      // the click moved a probe
    } else {
      editor.click(view, mouse);
    }
    editor.dragId = -1;
  }
}

// ---- a frame ----------------------------------------------------------------

void App::frame(const char* capture) {
  pictures.ensure(model.catalog());  // must happen outside BeginDrawing
  handleKeys();
  handleMouse();

  frameSeconds_ = fixedStep ? 1.0f / 60.0f : std::min(GetFrameTime(), 0.1f);
  const int steps = std::clamp(int(std::lround(frameSeconds_ / kTimeStep)), 1, kMaxStepsPerFrame);
  if (!menu.open) model.advance(kTimeStep, steps);  // the menu pauses the bench
  audio.feed(model.sound());
  hud.sample();

  draw(capture);
}

void App::draw(const char* capture) {
  const Vector2 mouse = GetMousePosition();
  const Camera3D view = camera.view();
  const bool overlay = inventory.open || menu.open || code.open;  // something covers the bench

  BeginDrawing();
  ClearBackground({20, 21, 26, 255});
  DrawRectangleGradientV(0, 0, GetScreenWidth(), GetScreenHeight(), {70, 78, 96, 255}, {26, 27, 33, 255});

  BeginMode3D(view);
  g.begin(view);
  scene::Options options;
  options.showCurrent = showCurrent;
  options.mouseOverHud = mouseOverHud(mouse);
  options.dragging = editor.dragId >= 0 && dragged_ >= kDragThreshold;
  options.seconds = frameSeconds_;
  options.soundLevel = audio.level();
  for (int ch = 0; ch < BoardModel::kProbes && scope.open; ++ch) options.probes[ch] = model.probe(ch);
  scene::draw(g, model, editor, view, flow, options);
  EndMode3D();

  scene::drawBoardLabels(g, model, view, camera.distance);
  scene::drawChipLabels(g, model, view, camera.distance);
  if (!overlay) {
    hud.drawNameTags(view, mouseOverHud(mouse));
    hud.drawSelectedTag(view);
  }
  hud.drawBattery();
  hud.drawCorner(showCurrent, !audio.muted && audio.playing(), scope.open);
  hud.drawHotbar(!menu.open);
  hud.drawNotices(toast);
  if (!overlay) scope.draw();
  inventory.draw(pictures, editor.slots);
  code.draw();
  menu.draw(showCurrent);

  if (capture) {
    rlDrawRenderBatchActive();  // flush the pending 2D drawing first
    const Image shot = LoadImageFromScreen();
    ExportImage(shot, capture);
    UnloadImage(shot);
  }
  EndDrawing();
}
