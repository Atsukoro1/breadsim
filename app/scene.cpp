#include "scene.hpp"

#include <unordered_map>

#include "scope.hpp"

#include <algorithm>
#include <cmath>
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

void drawParts(shapes::Painter& s, const BoardModel& model, float seconds) {
  for (const Part& p : model.parts()) {
    const Vector3 a = pos(p.a), b = pos(p.b);
    const CatalogEntry* e = model.entryOf(p);
    switch (p.kind) {
      case PartKind::Wire: s.wire(a, b, shapes::wireColor(p.id)); break;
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

void draw(gfx::Renderer& g, const BoardModel& model, const Editor& editor, const Camera3D& camera, FlowBeads& flow,
          const Options& options) {
  shapes::Painter s{g};
  s.board(model);
  s.battery(pos(model.batteryPlus()), pos(model.batteryMinus()));
  drawParts(s, model, options.seconds);
  drawEditorMarkers(g, s, model, editor, camera, options);
  if (options.showCurrent) flow.draw(g, model, options.seconds);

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

void drawChipLabels(const gfx::Renderer& g, const BoardModel& model, const Camera3D& camera, float cameraDistance) {
  const float size = std::clamp(700.0f / cameraDistance, 9.0f, 16.0f);
  for (const Part& p : model.parts()) {
    const CatalogEntry* e = model.entryOf(p);
    if (p.kind != PartKind::Chip || e->chip == ChipType::SevenSegment || e->chip == ChipType::BarGraph) continue;
    const size_t n = p.pins.size();
    const Vector3 centre = Vector3Lerp(Vector3Lerp(pos(p.pins[0]), pos(p.pins[n / 2 - 1]), 0.5f),
                                       Vector3Lerp(pos(p.pins[n - 1]), pos(p.pins[n / 2]), 0.5f), 0.5f);
    const Vector2 at = GetWorldToScreen(lifted(centre, 1.3f), camera);
    g.text(e->name.c_str(), at.x - g.width(e->name.c_str(), size, true) / 2, at.y - size / 2, size, {214, 216, 222, 255}, true);
  }
}

void drawBoardLabels(const gfx::Renderer& g, const BoardModel& model, const Camera3D& camera, float cameraDistance) {
  const float size = std::clamp(560.0f / cameraDistance, 9.0f, 15.0f);
  const Color ink = {122, 114, 98, 255};
  auto at = [&](Vector3 world, const char* s) {
    const Vector2 p = GetWorldToScreen(world, camera);
    g.text(s, p.x - g.width(s, size) / 2, p.y - size / 2, size, ink);
  };
  for (char col = 'a'; col <= 'j'; ++col) {
    const float z = float(BoardModel::z(HoleRef::strip(col, 1)));
    const char label[2] = {col, 0};
    at({0.1f, 0.0f, z}, label);
    at({model.rows() + 0.9f, 0.0f, z}, label);
  }
  for (int row = 1; row <= model.rows(); ++row)
    if (row == 1 || row % 5 == 0)
      for (float z : {-6.25f, 6.25f}) at({float(row), 0.0f, z}, TextFormat("%d", row));
}

}  // namespace scene
