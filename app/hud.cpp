#include "hud.hpp"

#include <algorithm>
#include <cmath>

#include "bsim/board/storage.hpp"
#include "format.hpp"
#include "picking.hpp"
#include "pin_names.hpp"

using namespace bsim;
using namespace ui;

void Hud::label(const char* s, float x, float y, float size, Color c, bool heavy) const {
  g_.text(s, x + 1.5f, y + 1.5f, size, kShadow, heavy);
  g_.text(s, x, y, size, c, heavy);
}

// ---- status bar and notices -------------------------------------------------

void Hud::drawStatus(const Camera3D& camera, bool mouseOverHud) const {
  const float W = float(GetScreenWidth()), H = float(GetScreenHeight()), y = H - kStatusBar;
  DrawRectangleRec({0, y, W, kStatusBar}, kPanel);
  DrawRectangleRec({0, y, W, 1}, kPanelEdge);

  // Right: the hole under the cursor, the part count, the frame rate.
  // Right, in fields as an EDA status bar has them: the hole under the cursor and its voltage, then counts.
  std::string right = TextFormat("%d parts   |   %d fps", int(model_.parts().size()), GetFPS());
  if (!mouseOverHud)
    if (const auto hole = pick::holeAt(model_, camera, GetMousePosition())) {
      const auto volts = model_.holeVoltage(*hole);
      right = format::upper(holeToText(*hole)) + (volts ? TextFormat("  %.2f V", *volts) : "  --") + "   |   " + right;
    }
  const float rightWidth = g_.width(right.c_str(), 11);
  g_.text(right.c_str(), W - 10 - rightWidth, y + 4, 11, kFaint);

  // Left: the tool in hand and what to do with it.
  const std::string tool = editor_.slotName(editor_.slots[editor_.activeSlot]);
  g_.text(tool.c_str(), 10, y + 4, 11, kDim, true);
  const float x = 10 + g_.width(tool.c_str(), 11, true) + 12;
  g_.text(g_.fit(editor_.hint(), 11, W - x - rightWidth - 40).c_str(), x, y + 4, 11, kFaint);
}

void Hud::drawNotices(const Toast& toast) const {
  const Rectangle view = viewport();
  float y = view.y + 10;
  auto banner = [&](const std::string& full, Color c) {
    const std::string s = g_.fit(full, 12, view.width - 120, true);
    const float w = g_.width(s.c_str(), 12, true) + 30, x = view.x + (view.width - w) / 2;
    fillRound({x, y, w, 22}, 4, {22, 24, 30, 244});
    strokeRound({x, y, w, 22}, 4, 1.0f, c);
    DrawCircleV({x + 11, y + 11}, 3.5f, c);
    g_.text(s.c_str(), x + 21, y + 5, 12, kText, true);
    y += 27;
  };
  if (model_.batteryCurrent() > 1.0) banner(TextFormat("Short circuit: the battery is pushing %.1f A", model_.batteryCurrent()), kWarn);
  const auto burnt = std::count_if(model_.parts().begin(), model_.parts().end(), [](const Part& p) { return p.burnt; });
  if (burnt > 0) banner("A part burnt out.  Too much current: remove it and add a resistor", kWarn);
  if (model_.failedSteps() > 0) banner(TextFormat("%d solver steps failed", model_.failedSteps()), kWarn);
  if (toast.showing()) banner(toast.text, toast.color);
}

// ---- what a part says about itself -----------------------------------------

std::string Hud::titleOf(const Part& p) const {
  const CatalogEntry* e = model_.entryOf(p);
  if (!e) return std::string("Wire  ") + kWireColorNames[p.color];
  if (p.kind == PartKind::Sensor) return e->label + "  " + e->sensorReading(p.position);
  const bool hasValue = p.kind == PartKind::Resistor || p.kind == PartKind::Capacitor || p.kind == PartKind::Potentiometer;
  return hasValue ? e->label + "  " + format::value(g_, p) : e->label;
}

Hud::Readings Hud::readingsOf(const Part& p) const {
  Readings out;
  const CatalogEntry* e = model_.entryOf(p);
  const double i = model_.current(p.id), v = model_.voltage(p.id);
  auto add = [&](const char* name, const std::string& value) { out.push_back({name, value}); };
  auto volts = [](double x) { return std::string(TextFormat("%.2f V", x)); };
  // Modules (a servo, a distance sensor, a display): what they are doing, then every leg by name.
  if (e && (e->isModule() || e->legs > 0)) {
    const std::string state = model_.chipState(p.id);
    if (!state.empty()) add("Now", state);
    if (p.kind == PartKind::Sensor) add("Sees", e->sensorReading(p.position));
    if (p.kind == PartKind::Switch) add("State", p.closed ? "on" : "off");
    for (const std::string& line : model_.displayText(p.id)) add("Shows", "\"" + line + "\"");
    const std::vector<double> pinVolts = model_.pinVoltages(p.id);
    for (size_t k = 0; k < pinVolts.size(); ++k) {
      const std::string name = k < e->pinNames.size() ? e->pinNames[k] : "";
      add(TextFormat("%d  %s", int(k) + 1, name.c_str()), volts(pinVolts[k]));
    }
    return out;
  }
  switch (p.kind) {
    case PartKind::Wire: add("Current", format::amps(i)); break;
    case PartKind::Resistor:
    case PartKind::Capacitor:
      add("Voltage", volts(v));
      add("Current", format::amps(i));
      break;
    case PartKind::Switch:
      add("State", p.closed ? "closed" : "open");
      add("Current", format::amps(i));
      break;
    case PartKind::Diode:
    case PartKind::Led:
      if (p.burnt) add("State", "burnt out");
      add("Voltage", volts(v));
      add("Current", format::amps(i));
      break;
    case PartKind::Potentiometer:
      add("Wiper", volts(model_.legVoltages(p.id)[1]));
      add("Turned", TextFormat("%d %%", int(std::lround(p.position * 100))));
      break;
    case PartKind::Transistor: {
      // Sort the leg figures into terminal order: (collector, base, emitter) or (drain, gate, source).
      const auto legAmps = model_.legCurrents(p.id), legVolts = model_.legVoltages(p.id);
      const std::string pinout = model_.pinoutOf(p);
      const char* terminals = e->isFet() ? "DGS" : "CBE";
      double amp[3] = {0, 0, 0}, volt[3] = {0, 0, 0};
      for (int leg = 0; leg < 3 && leg < int(pinout.size()); ++leg)
        for (int t = 0; t < 3; ++t)
          if (pinout[leg] == terminals[t]) amp[t] = legAmps[leg], volt[t] = legVolts[leg];
      if (e->isFet()) {
        add("Drain", format::amps(amp[0]));
        add("Gate-source", volts(volt[1] - volt[2]));
        add("Drain-source", volts(volt[0] - volt[2]));
      } else {
        add("Collector", format::amps(amp[0]));
        add("Base", format::amps(amp[1]));
        add("Collector-emitter", volts(volt[0] - volt[2]));
      }
      add("Legs", TextFormat("%c - %c - %c", pinout[0], pinout[1], pinout[2]));
      break;
    }
    case PartKind::Motor:
      add("Speed", TextFormat("%d rpm", int(std::lround(std::fabs(v) * 1000.0))));
      [[fallthrough]];
    case PartKind::Sounder:
      add("Voltage", volts(v));
      add("Current", format::amps(i));
      break;
    case PartKind::Sensor: {
      Part asResistor;
      asResistor.kind = PartKind::Resistor;
      asResistor.value = e->sensorOhms(p.position);
      add("Sees", e->sensorReading(p.position));
      add("Resistance", format::value(g_, asResistor));
      add("Voltage", volts(v));
      add("Current", format::amps(i));
      break;
    }
    case PartKind::RgbLed: {
      const std::vector<double> colours = model_.lights(p.id);
      const char* names[3] = {"Red", "Green", "Blue"};
      for (size_t k = 0; k < colours.size() && k < 3; ++k) add(names[k], format::amps(colours[k]));
      break;
    }
    case PartKind::Chip: {
      const std::string state = model_.chipState(p.id);
      if (!state.empty()) add("Now", state);
      // The pins as they sit on the chip: 1 down the left, the rest back up the right.
      const std::vector<double> v = model_.pinVoltages(p.id);
      const int n = int(v.size()), half = n / 2;
      auto pinName = [&](int pin) { return pin <= int(e->pinNames.size()) ? e->pinNames[pin - 1] : std::string(); };
      for (int row = 0; row < half; ++row) {
        const int left = row + 1, right = n - row;
        out.push_back({TextFormat("%2d %-6.6s %4.1f", left, pinName(left).c_str(), v[left - 1]),
                       TextFormat("%4.1f %6.6s %2d", v[right - 1], pinName(right).c_str(), right)});
      }
      break;
    }
  }
  return out;
}

// ---- floating tags ----------------------------------------------------------

void Hud::drawNameTag(const Part& p, const Camera3D& camera, bool withCurrent) const {
  const Vector2 at = GetWorldToScreen(pick::crown(p), camera);
  std::string s = g_.fit(titleOf(p), 13, 220, true);
  if (withCurrent && p.kind != PartKind::Capacitor) s += "   " + format::amps(model_.current(p.id));
  const float w = g_.width(s.c_str(), 13, true) + 16;
  const Rectangle r = {at.x - w / 2, at.y - 30, w, 22};
  fillRound(r, 6, {16, 18, 24, 215});
  g_.text(s.c_str(), r.x + 8, r.y + 4, 13, kText, true);
}

void Hud::drawNameTags(const Camera3D& camera, bool mouseOverHud) const {
  if (IsKeyDown(KEY_LEFT_ALT) || IsKeyDown(KEY_RIGHT_ALT)) {
    for (const Part& p : model_.parts())
      if (p.id != editor_.selected && p.kind != PartKind::Wire) drawNameTag(p, camera, true);
    return;
  }
  const Vector2 mouse = GetMousePosition();
  if (mouseOverHud || editor_.dragId >= 0) return;

  if (editor_.placingSomething()) {
    // While placing, name the hole, and what a leg put there would be joined to.
    if (const auto hole = pick::holeAt(model_, camera, mouse)) holeTag(*hole, mouse);
  } else if (const Part* p = model_.find(pick::hitAt(model_, camera, mouse).id)) {
    const bool onPin = drawPinTag(*p, camera, mouse);
    if (!onPin && p->id != editor_.selected) {  // a tooltip at the cursor, like any other program's
      std::string s = g_.fit(titleOf(*p), 13, 260, true);
      if (p->kind != PartKind::Capacitor && p->kind != PartKind::Chip) s += "   " + format::amps(model_.current(p->id));
      cursorTag(s, mouse);
    }
  } else if (const auto hole = pick::holeAt(model_, camera, mouse)) {
    holeTag(*hole, mouse);
  }
}

// What a hole is joined to through its strip: "F12   555 timer pin 3 OUT, Red LED +   4.51 V".
void Hud::holeTag(const HoleRef& hole, Vector2 mouse) const { cursorTag(holeText(hole), mouse); }

std::string Hud::holeText(const HoleRef& hole) const {
  std::string s = format::upper(holeToText(hole));
  if (!model_.isFree(hole)) s += "  taken";
  std::vector<std::string> joined;
  const std::vector<HoleRef> strip = model_.geometry().connected(hole);
  for (const Part& p : model_.parts()) {
    if (p.kind == PartKind::Wire) continue;
    for (int leg = 0; leg < int(p.pins.size()); ++leg)
      if (std::find(strip.begin(), strip.end(), p.pins[size_t(leg)]) != strip.end()) joined.push_back(pins::legDescription(model_, p, leg));
  }
  if (hole.onRail) joined.clear();  // a whole rail: too many to list, and the colour says what it is
  for (size_t i = 0; i < joined.size() && i < 3; ++i) s += (i == 0 ? "   " : ",  ") + joined[i];
  if (joined.size() > 3) s += TextFormat(",  and %d more", int(joined.size() - 3));
  if (const auto volts = model_.holeVoltage(hole); volts && (showVoltage || !joined.empty())) s += TextFormat("   %.2f V", *volts);
  return s;
}

void Hud::cursorTag(const std::string& s, Vector2 mouse) const {
  const float w = g_.width(s.c_str(), 13, true) + 16;
  fillRound({mouse.x + 18, mouse.y + 14, w, 22}, 6, {16, 18, 24, 225});
  g_.text(s.c_str(), mouse.x + 26, mouse.y + 18, 13, kText, true);
}

bool Hud::drawPinTag(const Part& p, const Camera3D& camera, Vector2 mouse) const {
  if (p.kind != PartKind::Chip && p.kind != PartKind::Transistor) return false;
  int nearest = -1;
  float best = 16.0f;  // pixels
  for (int i = 0; i < int(p.pins.size()); ++i) {
    const Vector3 at = {float(BoardModel::x(p.pins[i])), 0.25f, float(BoardModel::z(p.pins[i]))};
    const Vector2 s = GetWorldToScreen(at, camera);
    const float d = std::hypot(s.x - mouse.x, s.y - mouse.y);
    if (d < best) best = d, nearest = i;
  }
  if (nearest < 0) return false;
  const CatalogEntry* e = model_.entryOf(p);
  std::string text;
  if (p.kind == PartKind::Chip) {
    const std::vector<double> v = model_.pinVoltages(p.id);
    const std::string name = nearest < int(e->pinNames.size()) ? e->pinNames[nearest] : "";
    text = TextFormat("pin %d   %s", nearest + 1, name.c_str());
    if (nearest < int(v.size())) text += TextFormat("   %.2f V", v[nearest]);
  } else {
    const std::string pinout = model_.pinoutOf(p);
    const char letter = nearest < int(pinout.size()) ? pinout[nearest] : '?';
    const char* name = letter == 'C' ? "collector" : letter == 'B' ? "base" : letter == 'E' ? "emitter" :
                       letter == 'D' ? "drain" : letter == 'G' ? "gate" : letter == 'S' ? "source" : "leg";
    text = TextFormat("%s   %.2f V", name, model_.legVoltages(p.id)[nearest]);
  }
  cursorTag(text, mouse);
  return true;
}

void Hud::drawWarnings(const Camera3D& camera) const {
  for (const Part& p : model_.parts()) {
    if (!p.burnt) continue;
    const Vector2 at = GetWorldToScreen(pick::crown(p), camera);
    const char* text = "burnt out";
    const float w = g_.width(text, 12, true) + 34;
    const Rectangle r = {at.x - w / 2, at.y - 34, w, 22};
    fillRound(r, 11, {70, 22, 16, 235});
    strokeRound(r, 11, 1.5f, kWarn);
    DrawCircleV({r.x + 12, r.y + 11}, 7.0f, kWarn);
    g_.text("!", r.x + 10, r.y + 4, 13, {40, 12, 8, 255}, true);
    g_.text(text, r.x + 24, r.y + 5, 12, kText, true);
  }
}

Rectangle Hud::viewButton(int i) {
  const Rectangle view = viewport();
  return {view.x + view.width - 30, view.y + 8 + 28.0f * float(i), 24, 24};
}

int Hud::viewButtonAt(Vector2 mouse) {
  for (int i = 0; i < kViewButtons; ++i)
    if (CheckCollisionPointRec(mouse, viewButton(i))) return i;
  return -1;
}

void Hud::drawViewButtons() const {
  const char* tips[kViewButtons] = {"Reset the view  (Home)", "Look from above"};
  for (int i = 0; i < kViewButtons; ++i) {
    const Rectangle r = viewButton(i);
    const bool over = hot(r);
    fillRound(r, 4, over ? Color{52, 56, 68, 235} : Color{28, 30, 36, 210});
    const Vector2 c = centre(r);
    const Color ink = over ? kText : kDim;
    if (i == 0) {  // a house: back to the starting view
      DrawTriangle({c.x, c.y - 7}, {c.x - 7, c.y - 1}, {c.x + 7, c.y - 1}, ink);
      DrawRectangleRec({c.x - 5, c.y - 1, 10, 7}, ink);
      DrawRectangleRec({c.x - 1.5f, c.y + 2, 3, 4}, over ? Color{52, 56, 68, 255} : Color{28, 30, 36, 255});
    } else {  // a square seen from above, with a dot in the middle
      DrawRectangleLinesEx({c.x - 6, c.y - 6, 12, 12}, 1.4f, ink);
      DrawCircleV(c, 2.0f, ink);
    }
    if (over) {
      const float w = g_.width(tips[i], 11) + 14;
      fillRound({r.x - w - 6, r.y + 2, w, 20}, 4, kTag);
      g_.text(tips[i], r.x - w + 1, r.y + 6, 11, kText);
    }
  }
}

void Hud::drawFlowLegend(bool electrons, bool aboveScale) const {
  const Rectangle view = viewport();
  const char* text = electrons ? "electrons   (log speed)" : "current   (log speed)";
  const float w = g_.width(text, 11) + 26, h = 20, x = view.x + 8, y = view.y + view.height - h - 8 - (aboveScale ? 24 : 0);
  fillRound({x, y, w, h}, 4, {22, 24, 30, 220});
  DrawCircleV({x + 10, y + h / 2}, 4.5f, {20, 20, 20, 255});
  DrawCircleV({x + 10, y + h / 2}, 3.2f, electrons ? Color{64, 224, 255, 255} : Color{255, 214, 0, 255});
  g_.text(text, x + 19, y + 4, 11, kDim);
}

void Hud::drawVoltageScale() const {
  const Rectangle view = viewport();
  const float w = 160, h = 20, x = view.x + 8, y = view.y + view.height - h - 8;
  fillRound({x, y, w, h}, 4, {22, 24, 30, 220});
  g_.text("0 V", x + 7, y + 4, 11, kDim);
  const float left = x + 32, right = x + w - 32;
  for (int i = 0; i < 40; ++i)
    DrawRectangleRec({left + (right - left) * float(i) / 40.0f, y + 7, (right - left) / 40.0f + 1.0f, 6}, voltColor(9.0 * i / 39.0));
  g_.text("9 V", x + w - 26, y + 4, 11, kDim);
}
