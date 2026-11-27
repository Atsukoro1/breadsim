#include "scene.hpp"

#include <unordered_map>

#include "scope.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <optional>
#include <vector>

#include <raymath.h>
#include <rlgl.h>

#include "picking.hpp"
#include "shapes.hpp"
#include "style.hpp"

using namespace bsim;
using shapes::lifted;
using shapes::pos;

namespace scene {

namespace {

const Color kFits = {96, 232, 128, 255}, kDoesNotFit = {240, 76, 66, 255};
constexpr double kFullBrightness = 0.015;  // amps at which an LED looks fully lit

float glow(const BoardModel& model, const Part& p) {
  return p.burnt ? 0.0f : float(std::clamp(model.current(p.id) / kFullBrightness, 0.0, 1.0));
}

// Brightness of each LED inside a display or an RGB LED.
std::vector<float> lightLevels(const BoardModel& model, const Part& p) {
  std::vector<float> levels;
  for (double amps : model.lights(p.id)) levels.push_back(float(std::clamp(amps / 0.010, 0.0, 1.0)));
  return levels;
}

std::vector<Vector3> pinPositions(const Part& p) {
  std::vector<Vector3> out;
  for (const HoleRef& pin : p.pins) out.push_back(pos(pin));
  return out;
}

// What an RGB LED looks like with its three colours at these levels: the colour, and how bright overall.
unsigned mixedColor(const std::vector<float>& rgbLevels, float& brightness) {
  const float r = rgbLevels.size() > 0 ? rgbLevels[0] : 0, g = rgbLevels.size() > 1 ? rgbLevels[1] : 0,
              b = rgbLevels.size() > 2 ? rgbLevels[2] : 0;
  brightness = std::max(r, std::max(g, b));
  if (brightness < 0.01f) return 0xD8DCE6;  // clear lens, unlit
  const auto channel = [&](float v) { return unsigned(std::clamp(v / brightness, 0.0f, 1.0f) * 255.0f); };
  return (channel(r) << 16) | (channel(g) << 8) | channel(b);
}

// Parts drawn by their catalog entry's `shape` rather than by their kind. False if this is not one of them.
bool drawShaped(shapes::Painter& s, const BoardModel& model, const Part& p, const CatalogEntry& e) {
  const std::vector<Vector3> pins = pinPositions(p);
  if (e.shape == "nano") {
    const std::vector<double> v = model.pinVoltages(p.id);  // pins 27 (5V), 29 (GND) and 16 (D13)
    const bool powered = v.size() == 30 && v[26] - v[28] > 2.5;
    s.nano(pins, powered, powered && v[15] - v[28] > 2.5);
  } else if (e.shape == "servo") {
    int degrees = 90;
    std::sscanf(model.chipState(p.id).c_str(), "horn at %d deg", &degrees);
    s.servo(pins, float(degrees));
  } else if (e.shape == "hcsr04") {
    s.ultrasonic(pins);
  } else if (e.shape == "lcd") {
    s.lcd(pins, model.displayLit(p.id));
  } else if (e.shape == "pir") {
    s.motionSensor(pins, p.closed);
  } else if (e.shape == "slide") {
    s.slideSwitch(pins, p.closed);
  } else if (e.shape == "tilt") {
    s.tiltSwitch(pins.front(), pins.back(), p.closed);
  } else if (e.shape == "joystick") {
    s.joystick(pins, float(p.position), p.closed);
  } else if (e.shape == "7805") {
    s.powerTransistor(pins[0], pins[1], pins[2]);
  } else if (e.shape == "tmp36") {
    s.transistor(pins[0], pins[1], pins[2]);
  } else {
    return false;
  }
  return true;
}

void drawChip(shapes::Painter& s, const BoardModel& model, const Part& p, const CatalogEntry& e) {
  const std::vector<Vector3> pins = pinPositions(p);
  switch (e.chip) {
    case ChipType::SevenSegment: s.sevenSegment(pins, lightLevels(model, p), e.color); break;
    case ChipType::BarGraph: s.barGraph(pins, lightLevels(model, p), e.color); break;
    case ChipType::Relay: s.relay(pins, model.chipState(p.id).rfind("pulled", 0) == 0); break;
    default: s.chip(pins); break;
  }
}

// How far round a motor's propeller is. Each motor's angle is carried from frame to frame.
float spin(const BoardModel& model, const Part& p, float seconds) {
  static std::unordered_map<int, float> angles;
  float& angle = angles[p.id];
  angle = std::fmod(angle + float(model.voltage(p.id)) * 3.0f * seconds, 2.0f * PI);  // not to scale: slow enough to see
  return angle;
}

// The voltage view: a coloured bar along every strip and rail that has something plugged into it.
void drawStripVoltages(gfx::Renderer& g, const BoardModel& model) {
  for (const HoleRef& first : model.geometry().strips()) {
    const auto volts = model.holeVoltage(first);
    if (!volts) continue;
    const std::vector<HoleRef> holes = model.geometry().connected(first);
    const Vector3 a = pos(holes.front()), b = pos(holes.back());
    const Vector3 size = first.onRail ? Vector3{b.x - a.x + 0.8f, 0.02f, 0.5f} : Vector3{0.5f, 0.02f, std::fabs(b.z - a.z) + 0.8f};
    g.box(lifted(Vector3Lerp(a, b, 0.5f), 0.02f), size, ui::voltColor(*volts, 215), 1.0f, 0.0f);
  }
}

// The bench, the board and the jumper wires never change while nothing is edited, so they are
// merged into a few meshes (see gfx::Renderer::beginBake) and only rebuilt when they do.
struct StaticCache {
  gfx::Baked board, still;
  int boardRows = -1;
  unsigned stillKey = ~0u;
};
StaticCache& cache() {
  static StaticCache c;
  return c;
}

void drawBoard(gfx::Renderer& g, shapes::Painter& s, const BoardModel& model) {
  StaticCache& c = cache();
  if (c.boardRows != model.rows()) {
    c.board.unload();
    g.beginBake();
    s.board(model);
    s.battery(pos(model.batteryPlus()), pos(model.batteryMinus()));  // never moves either
    c.board = g.endBake();
    c.boardRows = model.rows();
  }
  g.draw(c.board);
}

// Parts whose picture never changes while they sit there: no light, no moving piece, no state.
bool looksStill(const Part& p, const CatalogEntry* e) {
  switch (p.kind) {
    case PartKind::Resistor:
    case PartKind::Capacitor:
    case PartKind::Transistor: return true;
    case PartKind::Chip:
      return e && e->shape.empty() && e->legs == 0 && e->chip != ChipType::SevenSegment && e->chip != ChipType::BarGraph &&
             e->chip != ChipType::Relay;
    default: return false;
  }
}

void drawStillPart(shapes::Painter& s, const BoardModel& model, const Part& p, const CatalogEntry* e) {
  const Vector3 a = pos(p.a), b = pos(p.b);
  switch (p.kind) {
    case PartKind::Resistor: s.resistor(a, b, p.value); break;
    case PartKind::Capacitor: s.capacitor(a, b, p.value); break;
    case PartKind::Transistor:
      if (e->device == CatalogEntry::Device::Mosfet) s.powerTransistor(a, pos(p.mid), b);
      else s.transistor(a, pos(p.mid), b);
      break;
    case PartKind::Chip: drawChip(s, model, p, *e); break;
    default: break;
  }
}

// The jumper wires and every part that looks still, merged; rebuilt whenever the board is edited.
void drawStill(gfx::Renderer& g, shapes::Painter& s, const BoardModel& model, bool showVoltage) {
  StaticCache& c = cache();
  const unsigned key = model.revision() * 2u + (showVoltage ? 1u : 0u);
  if (c.stillKey != key) {
    c.still.unload();
    g.beginBake();
    for (const Part& p : model.parts()) {
      if (p.kind == PartKind::Wire && !showVoltage) s.wire(pos(p.a), pos(p.b), shapes::wireColor(p.color));
      else if (looksStill(p, model.entryOf(p))) drawStillPart(s, model, p, model.entryOf(p));
    }
    c.still = g.endBake();
    c.stillKey = key;
  }
  g.draw(c.still);
  if (showVoltage)  // coloured by voltage, which changes all the time: drawn as they are
    for (const Part& p : model.parts())
      if (p.kind == PartKind::Wire) s.wire(pos(p.a), pos(p.b), ui::voltColor(model.legVoltages(p.id)[0]));
}

void drawParts(shapes::Painter& s, const BoardModel& model, float seconds) {
  for (const Part& p : model.parts()) {
    const Vector3 a = pos(p.a), b = pos(p.b);
    const CatalogEntry* e = model.entryOf(p);
    if (looksStill(p, e)) continue;  // see drawStill
    if (e && !e->shape.empty() && drawShaped(s, model, p, *e)) continue;
    switch (p.kind) {
      case PartKind::Wire: break;  // see drawWires
      case PartKind::Resistor: s.resistor(a, b, p.value); break;
      case PartKind::Capacitor: s.capacitor(a, b, p.value); break;
      case PartKind::Switch:
        if (e->momentary) s.pushButton(a, b, p.closed);
        else s.toggle(a, b, p.closed);
        break;
      case PartKind::Diode: s.diode(a, b, e->color, p.burnt); break;
      case PartKind::Led: s.ledBase(a, b, e->color, glow(model, p), p.burnt); break;
      case PartKind::Transistor:
        if (e->device == CatalogEntry::Device::Mosfet) s.powerTransistor(a, pos(p.mid), b);
        else s.transistor(a, pos(p.mid), b);
        break;
      case PartKind::Potentiometer: s.potentiometer(a, pos(p.mid), b, float(p.position)); break;
      case PartKind::RgbLed: s.rgbLedBase(pinPositions(p)); break;
      case PartKind::Chip: drawChip(s, model, p, *e); break;
      case PartKind::Sounder:
        if (e->sounder == CatalogEntry::Sounder::Buzzer) s.buzzer(a, b);
        else s.speaker(a, b);
        break;
      case PartKind::Motor: s.motor(a, b, spin(model, p, seconds)); break;
      case PartKind::Sensor:
        if (e->sensor == CatalogEntry::Sensor::Light) s.lightSensor(a, b, float(p.position));
        else if (e->sensor == CatalogEntry::Sensor::Water) s.waterSensor(a, b, float(p.position));
        else s.thermistor(a, b, float(p.position));
        break;
    }
  }
}

// Is this sounder making noise? A buzzer needs enough voltage; a speaker needs the bench to be loud.
bool sounding(const BoardModel& model, const Part& p, float soundLevel) {
  if (p.kind != PartKind::Sounder) return false;
  if (model.entryOf(p)->sounder == CatalogEntry::Sounder::Buzzer) return std::fabs(model.voltage(p.id)) >= 3.0;
  return soundLevel > 0.03f && std::fabs(model.current(p.id)) > 1e-6;
}

// Where a part would go: the two holes and a bar between them, green or red.
void drawGhost(gfx::Renderer& g, shapes::Painter& s, const HoleRef& a, const HoleRef& b, bool fits) {
  const Color c = fits ? kFits : kDoesNotFit;
  s.marker(a, c);
  s.marker(b, c);
  g.rod(lifted(pos(a), 0.9f), lifted(pos(b), 0.9f), 0.12f, c, 1.0f, 0.0f);
}

void drawEditorMarkers(gfx::Renderer& g, shapes::Painter& s, const BoardModel& model, const Editor& editor,
                       const Camera3D& camera, const Options& options) {
  if (const Part* p = editor.selectedPart())
    for (const HoleRef& pin : p->pins) s.marker(pin, ui::kGold);
  for (int ch = 0; ch < 2; ++ch)
    if (options.probes[ch]) s.probe(*options.probes[ch], Scope::colourOf(ch));

  const Vector2 mouse = GetMousePosition();
  if (editor.placingSomething()) {
    const auto hover = pick::holeAt(model, camera, mouse);
    if (editor.first) s.marker(*editor.first, kFits);
    // The holes the board joins to the one under the cursor: what a leg put here would touch.
    if (hover && !options.mouseOverHud)
      for (const HoleRef& mate : model.geometry().connected(*hover))
        if (!(mate == *hover)) s.marker(mate, {255, 204, 72, 120});
    // A chip in hand: show every hole it would take.
    const auto chipEnds = hover && editor.tool == Tool::Place ? model.chipEnds(editor.placing, *hover) : std::nullopt;
    if (chipEnds && !options.mouseOverHud) {
      const bool fits = model.canPlace(editor.placing, chipEnds->first, chipEnds->second);
      std::vector<HoleRef> pins = model.pinsOf(editor.placing, chipEnds->first, chipEnds->second);
      if (pins.empty()) pins = {chipEnds->first, chipEnds->second};  // it runs off the board: mark the ends at least
      for (const HoleRef& pin : pins) s.marker(pin, fits ? kFits : kDoesNotFit);
    } else if (hover && !options.mouseOverHud) {
      if (editor.first) drawGhost(g, s, *editor.first, *hover, model.canPlace(editor.placingKind(), *editor.first, *hover));
      else s.marker(*hover, model.isFree(*hover) ? kFits : kDoesNotFit);
    }
  }
  if (options.dragging)
    if (const auto to = editor.dragTarget(camera, mouse))
      drawGhost(g, s, to->first, to->second, model.canMove(editor.dragId, to->first, to->second));
}

}  // namespace

// Text printed on a surface in the scene: centred on `at`, reading along `right`, with the tops of the
// letters away from `down`, `height` units tall. It is drawn into the 3D batch, so whatever stands in
// front of it hides it. The caller decides the depth state.
static void printText(const gfx::Renderer& g, const char* s, Vector3 at, Vector3 right, Vector3 down, float height, Color c,
                      bool heavy = false, bool mono = false) {
  constexpr float kPx = 32.0f;  // the size the glyphs are laid out at before scaling
  const Font& font = mono ? g.mono : heavy ? g.bold : g.font;
  const float spacing = g.ownFont ? 0.0f : kPx / 10.0f;
  const float width = MeasureTextEx(font, s, kPx, spacing).x, k = height / kPx;
  const Vector3 normal = Vector3CrossProduct(right, down);
  Matrix m = MatrixIdentity();
  m.m0 = right.x * k, m.m1 = right.y * k, m.m2 = right.z * k;
  m.m4 = down.x * k, m.m5 = down.y * k, m.m6 = down.z * k;
  m.m8 = normal.x, m.m9 = normal.y, m.m10 = normal.z;
  m.m12 = at.x, m.m13 = at.y, m.m14 = at.z;
  rlPushMatrix();
  rlMultMatrixf(MatrixToFloat(m));
  DrawTextEx(font, s, {-width / 2, -kPx / 2}, kPx, spacing, c);
  rlPopMatrix();
}

// Column letters and row numbers, printed on the board like the real thing. Drawn with the board's
// other markings (no depth test), so the parts drawn afterwards cover them.
static void printBoardLabels(const gfx::Renderer& g, const BoardModel& model) {
  const Color ink = {130, 122, 104, 255};
  const Vector3 right = {1, 0, 0}, down = {0, 0, 1};
  for (char col = 'a'; col <= 'j'; ++col) {
    const float z = float(BoardModel::z(HoleRef::strip(col, 1)));
    const char label[2] = {col, 0};
    printText(g, label, {0.15f, 0.0f, z}, right, down, 0.55f, ink);
    printText(g, label, {model.rows() + 0.85f, 0.0f, z}, right, down, 0.55f, ink);
  }
  for (int row = 1; row <= model.rows(); ++row)
    if (row == 1 || row % 5 == 0)
      for (float z : {-6.3f, 6.3f}) printText(g, TextFormat("%d", row), {float(row), 0.0f, z}, right, down, 0.5f, ink);
}

// The part number on top of each chip, and the text on a character display's screen.
static void printChipMarkings(const gfx::Renderer& g, const BoardModel& model, const Camera3D& camera) {
  for (const Part& p : model.parts()) {
    const CatalogEntry* e = model.entryOf(p);
    if (p.kind != PartKind::Chip || e->chip == ChipType::SevenSegment || e->chip == ChipType::BarGraph) continue;
    if (e->legs > 0) {  // a module: its only lettering is a display's text, on the screen facing out
      const std::vector<std::string> lines = model.displayText(p.id);
      if (lines.empty()) continue;
      const shapes::Painter::RowFrame f = shapes::Painter::rowFrame(pos(p.pins.front()), pos(p.pins.back()));
      const Vector3 face = shapes::Painter::rowPoint(f, 0, shapes::Painter::kLcdFace, shapes::Painter::kLcdScreenY);
      if (Vector3DotProduct(Vector3Subtract(camera.position, face), f.front) <= 0.0f) continue;  // seen from behind
      const Color ink = model.displayLit(p.id) ? Color{28, 40, 12, 255} : Color{34, 44, 26, 230};
      for (int row = 0; row < int(lines.size()); ++row)
        for (int column = 0; column < int(lines[size_t(row)].size()); ++column) {
          const char text[2] = {lines[size_t(row)][size_t(column)], 0};
          if (text[0] == ' ') continue;
          const Vector3 cell = Vector3Add(shapes::Painter::lcdCell(f, column, row), Vector3Scale(f.front, 0.03f));
          printText(g, text, cell, f.along, {0, -1, 0}, shapes::Painter::kLcdCharHeight * 1.05f, ink, false, true);
        }
      continue;
    }
    const size_t n = p.pins.size();
    const Vector3 first = pos(p.pins[0]), endOfRow = pos(p.pins[n / 2 - 1]), last = pos(p.pins[n - 1]);
    const Vector3 along = Vector3Normalize(Vector3Subtract(endOfRow, first)), across = Vector3Normalize(Vector3Subtract(first, last));
    const Vector3 centre = Vector3Lerp(Vector3Lerp(first, endOfRow, 0.5f), Vector3Lerp(last, pos(p.pins[n / 2]), 0.5f), 0.5f);
    const bool nano = e->shape == "nano", relay = e->chip == ChipType::Relay;
    // The Nano's name goes on the clear end of its board, past the processor.
    const Vector3 where = nano ? Vector3Lerp(centre, Vector3Lerp(first, last, 0.5f), 0.55f) : centre;
    const float top = nano ? 0.89f : relay ? 1.65f : 1.25f;
    const float bodyLength = Vector3Distance(first, endOfRow) + 1.0f;
    const float letterWidth = g.width(e->name.c_str(), 32, true) / 32.0f;  // per unit of height
    const float height = std::min(nano ? 0.8f : 0.62f, 0.8f * bodyLength / std::max(letterWidth, 0.1f));
    printText(g, e->name.c_str(), lifted(where, top + 0.02f), along, across, height, {196, 198, 204, 255}, true);
  }
}

void draw(gfx::Renderer& g, const BoardModel& model, const Editor& editor, const Camera3D& camera, FlowBeads& flow,
          const Options& options) {
  shapes::Painter s{g};
  drawBoard(g, s, model);
  rlDisableDepthTest();  // the board's printing and the voltage colours lie on it like its other markings
  if (options.showVoltage) drawStripVoltages(g, model);
  printBoardLabels(g, model);
  rlDrawRenderBatchActive();
  rlEnableDepthTest();
  drawStill(g, s, model, options.showVoltage);
  drawParts(s, model, options.seconds);
  // Printing on parts: hidden by what is in front of it, but writing no depth of its own, so the
  // see-through corners of its letters never cut holes in what is drawn later.
  rlDisableBackfaceCulling();
  rlDisableDepthMask();
  printChipMarkings(g, model, camera);
  rlDrawRenderBatchActive();
  rlEnableDepthMask();
  rlEnableBackfaceCulling();
  drawEditorMarkers(g, s, model, editor, camera, options);
  if (options.showCurrent) flow.draw(model, camera, options.seconds);

  // See-through LED lenses go after everything solid.
  for (const Part& p : model.parts()) {
    if (p.kind == PartKind::Led) s.ledLens(pos(p.a), pos(p.b), model.entryOf(p)->color, glow(model, p), p.burnt);
    if (p.kind == PartKind::RgbLed) {
      float brightness = 0.0f;
      const unsigned color = mixedColor(lightLevels(model, p), brightness);
      s.ledLens(pos(p.a), pos(p.b), color, brightness, false);
    }
  }

  // Light spilling from lit LEDs: additive, and not written to the depth buffer.
  BeginBlendMode(BLEND_ADDITIVE);
  rlDisableDepthMask();
  for (const Part& p : model.parts()) {
    if (sounding(model, p, options.soundLevel)) s.soundRings(pos(p.a), pos(p.b), options.soundLevel, float(std::fmod(GetTime() * 1.6, 1.0)));
    if (p.kind == PartKind::Led) s.ledGlow(pos(p.a), pos(p.b), model.entryOf(p)->color, glow(model, p));
    if (p.kind == PartKind::RgbLed) {
      float brightness = 0.0f;
      const unsigned color = mixedColor(lightLevels(model, p), brightness);
      s.ledGlow(pos(p.a), pos(p.b), color, brightness);
    }
  }
  rlEnableDepthMask();
  EndBlendMode();
}

}  // namespace scene
