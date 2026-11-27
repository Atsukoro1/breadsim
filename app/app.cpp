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
constexpr int kStepsPerSingleStep = 10;   // N advances a millisecond
constexpr double kSpeedFactors[Toolbar::kSpeeds] = {1.0, 0.1, 0.01};
constexpr int kSpeedCount = Toolbar::kSpeeds;
}  // namespace

void App::start(const std::string& assetsDirectory) {
  // The default near plane (0.01) wastes the depth buffer's precision so close to the eye that parts a
  // few hundredths apart flicker at the usual viewing distance. Nothing is ever nearer than a few units.
  rlSetClipPlanes(0.5, 2000.0);
  g.load((assetsDirectory + "/DejaVuSans.ttf").c_str(), (assetsDirectory + "/DejaVuSans-Bold.ttf").c_str(),
         (assetsDirectory + "/DejaVuSansMono.ttf").c_str());
  const int library = files.loadLibraries(assetsDirectory + "/library");
  loadExample("counter");  // a 555, a 4026 and a display
  pictures.ensure(model.catalog());
  history.reset();
  (void)library;
  camera.distance = 58.0f;  // the bench view is the window less the panels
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

const char* App::speedLabel() const { return Toolbar::speedLabel(speed); }

void App::setSpeed(int index) {
  speed = std::clamp(index, 0, kSpeedCount - 1);
  stepCarry_ = 0.0;
}

void App::undo() {
  if (history.undo()) boardReplaced();
}

void App::redo() {
  if (history.redo()) boardReplaced();
}

// ---- input ------------------------------------------------------------------

bool App::mouseOverHud(Vector2 mouse) const {
  return code.open || toolbar.captures(mouse) || !CheckCollisionPointRec(mouse, ui::viewport()) || Hud::viewButtonAt(mouse) >= 0 ||
         (scope.open && CheckCollisionPointRec(mouse, scope.rect()));
}

void App::takeInHand(const std::string& part) {
  editor.equip(part);
  inventory.focus(false);
}

void App::act(Toolbar::Choice choice) {
  using A = Toolbar::Action;
  switch (choice.action) {
    case A::None: break;
    case A::New:
      model.clear();
      boardReplaced();
      break;
    case A::Open:
      if (files.load()) boardReplaced();
      break;
    case A::Save: files.save(); break;
    case A::Quit: wantsQuit = true; break;
    case A::Undo: undo(); break;
    case A::Redo: redo(); break;
    case A::Duplicate: editor.duplicateSelected(); break;
    case A::Flip: editor.flipSelected(); break;
    case A::Remove: editor.removeSelected(); break;
    case A::FindPart: inventory.focus(true); break;
    case A::Flow: showCurrent = !showCurrent; break;
    case A::Electrons: flow.electrons = !flow.electrons; break;
    case A::Voltage: showVoltage = !showVoltage; break;
    case A::PinLabels: pinLabels = !pinLabels; break;
    case A::PartsPanel: ui::showParts = !ui::showParts; break;
    case A::Inspector: ui::showInspector = !ui::showInspector; break;
    case A::ResetView: camera.reset(); break;
    case A::TopView: camera.lookFromAbove(); break;
    case A::Scope: scope.open = !scope.open; break;
    case A::Sound: audio.muted = !audio.muted; break;
    case A::Pause: paused = !paused; break;
    case A::Step: stepOnce(); break;
    case A::Speed: setSpeed(choice.arg >= 0 ? choice.arg : (speed + 1) % kSpeedCount); break;
    case A::Example: loadExample(choice.arg); break;
    case A::Tool: editor.selectSlot(choice.arg); break;
  }
}

void App::act(Inspector::Choice choice) {
  using A = Inspector::Action;
  const Part* p = editor.selectedPart();
  if (!p) return;
  switch (choice.action) {
    case A::None: break;
    case A::ValueDown: editor.nudge(-1); break;
    case A::ValueUp: editor.nudge(+1); break;
    case A::TypeValue: editor.beginTyping(); break;
    case A::Colour: model.setColor(p->id, choice.arg); break;
    case A::Flip: editor.flipSelected(); break;
    case A::Duplicate: editor.duplicateSelected(); break;
    case A::Remove: editor.removeSelected(); break;
    case A::Program: code.show(p->id); break;
    case A::SwapLegs: model.cyclePinout(p->id); break;
    case A::Toggle: model.setClosed(p->id, !p->closed); break;
    case A::Position: model.setPosition(p->id, choice.amount); break;
  }
}

void App::clickHud(Vector2 mouse) {
  if (code.open) {
    code.click(mouse);
    return;
  }
  if (toolbar.captures(mouse)) {
    act(toolbar.click(mouse));
    return;
  }
  if (const int view = Hud::viewButtonAt(mouse); view >= 0) {
    act({view == 0 ? Toolbar::Action::ResetView : Toolbar::Action::TopView, -1});
    return;
  }
  if (ui::showParts && CheckCollisionPointRec(mouse, ui::leftPanel())) {
    std::string part;
    if (inventory.click(mouse, part) == Inventory::Click::ChosePart) takeInHand(part);
  }
}

void App::handleKeys() {
  const bool ctrl = IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL) || IsKeyDown(KEY_LEFT_SUPER) || IsKeyDown(KEY_RIGHT_SUPER);
  const bool shift = IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT);
  if (IsKeyReleased(KEY_SPACE)) editor.switchKeyUp();  // whatever has the keyboard: never leave a button stuck down

  if (IsFileDropped()) {
    const FilePathList dropped = LoadDroppedFiles();
    for (unsigned i = 0; i < dropped.count; ++i)
      if (files.open(dropped.paths[i])) boardReplaced();
    UnloadDroppedFiles(dropped);
  }

  if (code.open) {
    code.handleKeys();  // every key is text
    return;
  }
  if (IsKeyPressed(KEY_F5)) files.save();
  if (IsKeyPressed(KEY_F9) && files.load()) boardReplaced();
  if (toolbar.menuOpen()) {
    if (IsKeyPressed(KEY_ESCAPE)) toolbar.closeMenu();
    return;
  }
  if (editor.typing) {
    editor.handleTyping();  // every key is part of the value
    return;
  }
  if (inventory.focused) {  // every key is part of the search
    std::string part;
    if (inventory.handleKeys(part)) {
      takeInHand(part);
      inventory.query.clear();
    }
    if (IsKeyPressed(KEY_ESCAPE)) {
      if (inventory.query.empty()) inventory.focus(false);
      else inventory.query.clear();
    }
    if (IsKeyPressed(KEY_TAB)) inventory.focus(false);
    return;
  }

  if (ctrl) {
    if (IsKeyPressed(KEY_Z) && !shift) undo();
    if (IsKeyPressed(KEY_Y) || (IsKeyPressed(KEY_Z) && shift)) redo();
    if (IsKeyPressed(KEY_D)) editor.duplicateSelected();
    if (IsKeyPressed(KEY_F)) {
      ui::showParts = true;
      inventory.focus(true);
    }
    if (IsKeyPressed(KEY_B)) ui::showParts = !ui::showParts;
    if (IsKeyPressed(KEY_J)) scope.open = !scope.open;  // the bottom panel, as in VS Code
    if (IsKeyPressed(KEY_I)) ui::showInspector = !ui::showInspector;
    if (IsKeyPressed(KEY_S)) files.save();
    return;  // no plain key means anything with Ctrl held
  }
  if (IsKeyPressed(KEY_TAB) || IsKeyPressed(KEY_SLASH)) {
    ui::showParts = true;
    inventory.focus(true);
  }
  if (IsKeyPressed(KEY_HOME)) camera.reset();
  for (int i = 0; i < Editor::kFirstPartSlot; ++i)
    if (IsKeyPressed(KEY_ONE + i)) editor.selectSlot(i);  // select, wire, erase
  if (IsKeyPressed(KEY_C)) showCurrent = !showCurrent;
  if (IsKeyPressed(KEY_V)) showVoltage = !showVoltage;
  if (IsKeyPressed(KEY_L)) pinLabels = !pinLabels;
  if (IsKeyPressed(KEY_P)) paused = !paused;
  if (IsKeyPressed(KEY_N)) stepOnce();
  if (IsKeyPressed(KEY_MINUS)) setSpeed(speed + 1);
  if (IsKeyPressed(KEY_EQUAL)) setSpeed(speed - 1);
  if (IsKeyPressed(KEY_F)) editor.flipSelected();
  if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER)) editor.beginTyping();
  if (IsKeyPressed(KEY_DELETE) || IsKeyPressed(KEY_BACKSPACE)) editor.removeSelected();
  if (IsKeyPressed(KEY_LEFT_BRACKET) || IsKeyPressedRepeat(KEY_LEFT_BRACKET)) editor.nudge(-1);
  if (IsKeyPressed(KEY_RIGHT_BRACKET) || IsKeyPressedRepeat(KEY_RIGHT_BRACKET)) editor.nudge(+1);
  if (IsKeyPressed(KEY_SPACE)) editor.switchKeyDown();
  if (IsKeyPressed(KEY_M)) audio.muted = !audio.muted;
  if (IsKeyPressed(KEY_O)) scope.open = !scope.open;
  if (scope.open) scope.handleKeys();
  if (IsKeyPressed(KEY_E)) code.show(editor.selected);
  // R turns a part round: a transistor steps through its leg orders, a two-legged part swaps ends.
  if (IsKeyPressed(KEY_R)) {
    if (editor.selectedPart() && editor.selectedPart()->kind == PartKind::Transistor) model.cyclePinout(editor.selected);
    else editor.flipSelected();
  }
  if (IsKeyPressed(KEY_ESCAPE)) editor.cancel();  // backs out one step at a time
  if (IsMouseButtonPressed(MOUSE_BUTTON_RIGHT)) {
    if (editor.first) editor.first.reset();
    else editor.selectSlot(0);
  }
}

void App::handleMouse() {
  const Vector2 mouse = GetMousePosition();
  const Camera3D view = camera.view();
  const bool onInspector = ui::showInspector && !code.open && !toolbar.captures(mouse) && CheckCollisionPointRec(mouse, ui::rightPanel());

  if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
    dragged_ = 0.0f;
    pressOnHud_ = mouseOverHud(mouse);
    editor.dragId = -1;
    if (onInspector) act(inspector.press(mouse));  // its buttons act as they go down
    // With the hand: a push button is held down, anything else may be dragged.
    if (!pressOnHud_ && editor.tool == Tool::Select && !editor.pressButtonAt(view, mouse)) editor.beginDrag(view, mouse);
  }
  if (IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
    const Vector2 delta = GetMouseDelta();
    dragged_ += std::fabs(delta.x) + std::fabs(delta.y);
    act(inspector.drag(mouse));  // a slider follows the mouse wherever it goes
    // Dragging empty bench turns the view; dragging a part moves it (see the release below).
    if (!pressOnHud_ && dragged_ >= kDragThreshold && editor.dragId < 0 && !editor.holdingButton()) camera.orbit(delta);
  }
  if (ui::showParts && CheckCollisionPointRec(mouse, ui::leftPanel()) && !code.open) inventory.scroll(GetMouseWheelMove());
  else if (!mouseOverHud(mouse)) camera.zoom(GetMouseWheelMove());

  if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
    inspector.release();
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
      inventory.focus(false);
      editor.click(view, mouse);
    }
    editor.dragId = -1;
  }
}

// ---- a frame ----------------------------------------------------------------

void App::frame(const char* capture) {
  const double started = GetTime();
  pictures.ensure(model.catalog());  // must happen outside BeginDrawing
  camera.raise = scope.open ? 0.2f : 0.0f;  // keep the bench clear of the scope docked below it
  handleKeys();
  handleMouse();

  frameSeconds_ = fixedStep ? 1.0f / 60.0f : std::min(GetFrameTime(), 0.1f);
  history.watch();

  int steps = std::clamp(int(std::lround(frameSeconds_ / kTimeStep)), 1, kMaxStepsPerFrame);
  if (speed > 0) {  // slow motion: often less than one step a frame, so carry the remainder
    const double wanted = frameSeconds_ / kTimeStep * kSpeedFactors[speed] + stepCarry_;
    steps = std::min(int(wanted), kMaxStepsPerFrame);
    stepCarry_ = wanted - int(wanted);
  }
  if (paused) steps = stepOnce_ ? kStepsPerSingleStep : 0;
  stepOnce_ = false;
  const double simStart = GetTime();
  if (steps > 0) model.advance(kTimeStep, steps);
  lastSimMs = (GetTime() - simStart) * 1e3;
  if (speed > 0 || paused) model.sound().clear();  // slowed sound would only be a rumble
  audio.feed(model.sound());
  inspector.sample();

  g.drawCalls = 0;
  draw(capture);
  lastDrawCalls = g.drawCalls;
  lastFrameMs = (GetTime() - started) * 1e3;
}

void App::draw(const char* capture) {
  const Vector2 mouse = GetMousePosition();
  const Camera3D view = camera.view();
  const bool overHud = mouseOverHud(mouse);

  BeginDrawing();
  ClearBackground({20, 21, 26, 255});
  DrawRectangleGradientV(0, 0, GetScreenWidth(), GetScreenHeight(), {70, 78, 96, 255}, {26, 27, 33, 255});

  BeginMode3D(view);
  g.begin(view);
  scene::Options options;
  options.showCurrent = showCurrent;
  options.showVoltage = showVoltage;
  options.pinLabels = pinLabels;
  options.mouseOverHud = overHud;
  options.dragging = editor.dragId >= 0 && dragged_ >= kDragThreshold;
  options.seconds = frameSeconds_;
  options.soundLevel = audio.level();
  for (int ch = 0; ch < BoardModel::kProbes && scope.open; ++ch) options.probes[ch] = model.probe(ch);
  scene::draw(g, model, editor, view, flow, options);
  EndMode3D();

  // Over the bench: labels, tags, notices, the scope.
  hud.showVoltage = showVoltage;
  if (!code.open) {
    hud.drawWarnings(view);
    hud.drawNameTags(view, overHud);
  }
  if (!code.open) hud.drawViewButtons();
  if (showVoltage) hud.drawVoltageScale();
  if (showCurrent) hud.drawFlowLegend(flow.electrons, showVoltage);
  hud.drawNotices(toast);
  if (!code.open) scope.draw();

  // Around it: the panels and bars.
  if (ui::showParts) inventory.draw(pictures, editor.tool == Tool::Place ? editor.placing : std::string());
  if (ui::showInspector) inspector.draw();
  hud.drawStatus(view, overHud);
  Toolbar::State bar;
  bar.paused = paused;
  bar.speed = speed;
  bar.seconds = model.time();
  bar.canUndo = history.canUndo();
  bar.canRedo = history.canRedo();
  bar.hasSelection = editor.selectedPart() != nullptr;
  bar.flow = showCurrent;
  bar.electrons = flow.electrons;
  bar.voltage = showVoltage;
  bar.pinLabels = pinLabels;
  bar.partsPanel = ui::showParts;
  bar.inspector = ui::showInspector;
  bar.scope = scope.open;
  bar.sound = !audio.muted && audio.playing();
  bar.hasSound = model.hasSounders();
  bar.tool = editor.tool == Tool::Select ? 0 : editor.tool == Tool::Wire ? 1 : editor.tool == Tool::Erase ? 2 : 3;
  bar.batteryAmps = model.batteryCurrent();
  toolbar.draw(bar);
  code.draw();

  if (capture) {
    rlDrawRenderBatchActive();  // flush the pending 2D drawing first
    const Image shot = LoadImageFromScreen();
    ExportImage(shot, capture);
    UnloadImage(shot);
  }
  const double presentStart = GetTime();
  EndDrawing();
  lastPresentMs = (GetTime() - presentStart) * 1e3;
}
