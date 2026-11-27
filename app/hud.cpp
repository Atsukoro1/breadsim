#include "hud.hpp"

#include <algorithm>
#include <cmath>

#include "bsim/board/storage.hpp"
#include "format.hpp"
#include "picking.hpp"

using namespace bsim;
using namespace ui;

namespace {
constexpr float kSlotSize = 66.0f, kSlotGap = 8.0f, kToolGap = 14.0f;  // a wider gap after the three tools
}

// ---- layout -----------------------------------------------------------------

Rectangle Hud::slotRect(int i) const {
  const float W = float(GetScreenWidth()), H = float(GetScreenHeight());
  const float total = Editor::kSlots * kSlotSize + (Editor::kSlots - 1) * kSlotGap + kToolGap;
  const float x = (W - total) / 2 + i * (kSlotSize + kSlotGap) + (i >= Editor::kFirstPartSlot ? kToolGap : 0.0f);
  return {x, H - kSlotSize - 18.0f, kSlotSize, kSlotSize};
}

Rectangle Hud::hotbarRect() const {
  const Rectangle a = slotRect(0), b = slotRect(Editor::kSlots - 1);
  return {a.x - 10, a.y - 10, b.x + b.width - a.x + 20, kSlotSize + 20};
}

void Hud::label(const char* s, float x, float y, float size, Color c, bool heavy) const {
  g_.text(s, x + 1.5f, y + 1.5f, size, kShadow, heavy);
  g_.text(s, x, y, size, c, heavy);
}

// ---- hotbar -----------------------------------------------------------------

void Hud::drawToolGlyph(Tool tool, Rectangle slot) const {
  const float cx = slot.x + slot.width / 2, cy = slot.y + slot.height / 2;
  if (tool == Tool::Select) {
    // Cursor arrow. Both windings, so it is never culled.
    const Vector2 tip = {cx - 9, cy - 13};
    DrawTriangle(tip, {tip.x, tip.y + 24}, {tip.x + 17, tip.y + 15}, kText);
    DrawTriangle(tip, {tip.x + 17, tip.y + 15}, {tip.x, tip.y + 24}, kText);
    DrawLineEx({tip.x + 6, tip.y + 16}, {tip.x + 13, tip.y + 28}, 4.5f, kText);
  } else if (tool == Tool::Erase) {
    const Color red = {240, 86, 76, 255};
    DrawLineEx({cx - 12, cy - 12}, {cx + 12, cy + 12}, 5.0f, red);
    DrawLineEx({cx - 12, cy + 12}, {cx + 12, cy - 12}, 5.0f, red);
  }
}

void Hud::drawHotbar(bool highlightHover) const {
  for (int i = 0; i < Editor::kSlots; ++i) {
    const Slot& slot = editor_.slots[i];
    Rectangle r = slotRect(i);
    const bool held = i == editor_.activeSlot, over = hot(r) && highlightHover;
    if (held) r = {r.x - 4, r.y - 10, r.width + 8, r.height + 8};  // the held slot stands proud
    fillRound({r.x + 2, r.y + 4, r.width, r.height}, 10, {0, 0, 0, 110});
    fillRound(r, 10, held ? Color{40, 42, 52, 240} : kSlot);
    strokeRound(r, 10, held ? 3.0f : 2.0f, held ? kGold : over ? Color{160, 166, 180, 255} : kSlotEdge);

    const Rectangle picture = {r.x + 5, r.y + 5, r.width - 10, r.height - 10};
    if (slot.tool == Tool::Place) {
      if (const CatalogEntry* e = model_.catalog().find(slot.entry)) pictures_.draw(*e, picture);
    } else if (slot.tool == Tool::Wire) {
      pictures_.drawWire(picture);
    } else {
      drawToolGlyph(slot.tool, r);
    }
    label(TextFormat("%d", (i + 1) % 10), r.x + 6, r.y + 3, 13, held ? kGold : kDim, true);
  }

  // What is in hand, and what to do with it.
  const float W = float(GetScreenWidth());
  const std::string name = g_.fit(editor_.slotName(editor_.slots[editor_.activeSlot]), 18, W - 60, true);
  const std::string hint = g_.fit(editor_.hint(), 13, W - 40);
  const float y = slotRect(0).y - 58;
  label(name.c_str(), (W - g_.width(name.c_str(), 18, true)) / 2, y, 18, kText, true);
  label(hint.c_str(), (W - g_.width(hint.c_str(), 13)) / 2, y + 24, 13, kDim);
}

// ---- gauges and notices -----------------------------------------------------

void Hud::drawBattery() const {
  const float x = 18, y = 16;
  const double amps = std::fabs(model_.batteryCurrent());
  const Color tone = amps > 1.0 ? kWarn : amps > 0.1 ? kGold : kGood;
  fillRound({x + 2, y + 3, 250, 54}, 10, {0, 0, 0, 100});
  fillRound({x, y, 250, 54}, 10, kSlot);
  strokeRound({x, y, 250, 54}, 10, 2.0f, kSlotEdge);
  // Battery picture.
  fillRound({x + 12, y + 14, 36, 26}, 4, {60, 64, 76, 255});
  DrawRectangleRec({x + 48, y + 21, 4, 12}, {60, 64, 76, 255});
  fillRound({x + 15, y + 17, 30, 20}, 3, tone);
  g_.text("9V", x + 20, y + 20, 13, {20, 22, 28, 255}, true);
  g_.text(format::amps(model_.batteryCurrent()).c_str(), x + 64, y + 9, 17, kText, true);
  // Load meter: 10 uA at the left to 10 A at the right, on a log scale.
  const float level = float(std::clamp((std::log10(std::max(amps, 1e-5)) + 5.0) / 6.0, 0.0, 1.0));
  for (int i = 0; i < 18; ++i)
    fillRound({x + 64 + 10.0f * i, y + 34, 7, 10}, 2, i < int(level * 18.0f + 0.5f) ? tone : Color{58, 62, 74, 255});
}

void Hud::drawCorner(bool showCurrent, bool soundOn, bool scopeOn) const {
  const float W = float(GetScreenWidth()), H = float(GetScreenHeight());
  const char* stats = TextFormat("%d parts    %.1f s    %d fps", int(model_.parts().size()), model_.time(), GetFPS());
  label(stats, W - 18 - g_.width(stats, 13), 18, 13, kDim);
  const char* flow = showCurrent ? "C   current flow on" : "C   current flow off";
  label(flow, W - 18 - g_.width(flow, 13), 38, 13, showCurrent ? kGold : kDim);
  const char* scope = scopeOn ? "O   scope on" : "O   scope";
  const float scopeWidth = g_.width(scope, 13);
  label(scope, W - 18 - scopeWidth, 58, 13, scopeOn ? kGold : kDim);
  if (model_.hasSounders()) {  // only worth a mention when something on the bench can make a noise
    const char* sound = soundOn ? "M   sound on" : "M   sound off";
    label(sound, W - 18 - scopeWidth - 22 - g_.width(sound, 13), 58, 13, soundOn ? kGold : kDim);
  }

  // Key reminders either side of the hotbar, where there is room for them.
  const float left = slotRect(0).x - 22, right = slotRect(Editor::kSlots - 1).x + kSlotSize + 22;
  const char* parts = "Tab   parts";
  const char* readings = "Alt   readings";
  const char* saving = "F5   save      F9   load";
  if (left - g_.width(readings, 13) > 8) {
    label(parts, left - g_.width(parts, 13), H - 62, 13, kDim);
    label(readings, left - g_.width(readings, 13), H - 40, 13, kDim);
  }
  if (right + g_.width(saving, 13) < W - 8) {
    label(saving, right, H - 62, 13, kDim);
    label("Esc   menu", right, H - 40, 13, kDim);
  }
}

void Hud::drawNotices(const Toast& toast) const {
  const float W = float(GetScreenWidth());
  float y = 22;
  auto banner = [&](const std::string& full, Color c) {
    const std::string s = g_.fit(full, 15, W - 620, true);  // keep clear of the battery gauge and the corner text
    const float w = g_.width(s.c_str(), 15, true) + 44, x = (W - w) / 2;
    fillRound({x + 2, y + 3, w, 36}, 18, {0, 0, 0, 110});
    fillRound({x, y, w, 36}, 18, {16, 18, 24, 240});
    strokeRound({x, y, w, 36}, 18, 2.0f, c);
    DrawCircleV({x + 18, y + 18}, 5.0f, c);
    g_.text(s.c_str(), x + 32, y + 10, 15, kText, true);
    y += 44;
  };
  if (model_.batteryCurrent() > 1.0) banner(TextFormat("Short circuit!  The battery is pushing %.1f A", model_.batteryCurrent()), kWarn);
  const auto burnt = std::count_if(model_.parts().begin(), model_.parts().end(), [](const Part& p) { return p.burnt; });
  if (burnt > 0) banner("A part burnt out.  Too much current: remove it and add a resistor", kWarn);
  if (model_.failedSteps() > 0) banner(TextFormat("%d solver steps failed", model_.failedSteps()), kWarn);
  if (toast.showing()) banner(toast.text, toast.color);
}

// ---- what a part says about itself -----------------------------------------

std::string Hud::titleOf(const Part& p) const {
  const CatalogEntry* e = model_.entryOf(p);
  if (!e) return "Wire";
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
        out.push_back({TextFormat("%d %s  %.1f V", left, pinName(left).c_str(), v[left - 1]),
                       TextFormat("%.1f V  %s %d", v[right - 1], pinName(right).c_str(), right)});
      }
      break;
    }
  }
  return out;
}

// ---- floating tags ----------------------------------------------------------

void Hud::sample() {
  if (historyOf_ != editor_.selected) {
    historyOf_ = editor_.selected;
    historyV_.clear();
    historyI_.clear();
  }
  if (!editor_.selectedPart()) return;
  historyV_.push_back(float(model_.voltage(editor_.selected)));
  historyI_.push_back(float(model_.current(editor_.selected) * 1e3));
  if (int(historyV_.size()) > kHistory) {
    historyV_.erase(historyV_.begin());
    historyI_.erase(historyI_.begin());
  }
}

void Hud::drawTrace(Rectangle r) const {
  fillRound(r, 5, {0, 0, 0, 120});
  DrawRectangleRec({r.x, r.y + r.height / 2, r.width, 1}, {255, 255, 255, 30});
  // Each trace is scaled to its own peak.
  auto trace = [&](const std::vector<float>& data, Color c) {
    if (data.size() < 2) return;
    float peak = 1e-9f;
    for (float v : data) peak = std::max(peak, std::fabs(v));
    const float mid = r.y + r.height / 2, scale = (r.height / 2 - 4) / peak;
    for (size_t i = 1; i < data.size(); ++i)
      DrawLineEx({r.x + r.width * float(i - 1) / float(kHistory - 1), mid - data[i - 1] * scale},
                 {r.x + r.width * float(i) / float(kHistory - 1), mid - data[i] * scale}, 1.6f, c);
  };
  trace(historyV_, {120, 200, 255, 255});
  trace(historyI_, kGold);
}

void Hud::drawSelectedTag(const Camera3D& camera) const {
  const Part* p = editor_.selectedPart();
  if (!p) return;
  const float W = float(GetScreenWidth()), H = float(GetScreenHeight());
  const Vector2 anchor = GetWorldToScreen(pick::crown(*p), camera);
  const Readings lines = readingsOf(*p);
  const std::string title = g_.fit(titleOf(*p), 17, 320, true);
  const bool adjustable = p->kind == PartKind::Resistor || p->kind == PartKind::Capacitor || p->kind == PartKind::Potentiometer ||
                          p->kind == PartKind::Sensor;
  const bool pushButton = p->kind == PartKind::Switch && model_.entryOf(*p)->momentary;
  const std::string keys = std::string(adjustable ? "[  ]  change    " : "") +
                           (pushButton ? "hold it, or Space    " : p->kind == PartKind::Switch ? "Space  toggle    " : "") +
                           (p->kind == PartKind::Transistor ? "R  swap legs    " : "") +
                           (p->kind == PartKind::Chip && model_.entryOf(*p)->chip == ChipType::Microcontroller ? "E  program    " : "") + "Del  remove";

  // Size the plate to its widest line.
  float w = std::max(g_.width(title.c_str(), 17, true), g_.width(keys.c_str(), 12)) + 28;
  for (const auto& [name, value] : lines) w = std::max(w, g_.width(name.c_str(), 13) + g_.width(value.c_str(), 14, true) + 52);
  w = std::max(w, 190.0f);
  const float h = 40 + 21.0f * float(lines.size()) + 46 + 26;
  Rectangle box = {anchor.x + 46, anchor.y - h - 30, w, h};
  box.x = std::clamp(box.x, 10.0f, W - w - 10);
  box.y = std::clamp(box.y, 84.0f, std::max(84.0f, H - h - 150));  // below the corner text, above the hotbar

  DrawLineEx(anchor, {box.x + 14, box.y + h}, 2.0f, kGold);  // leader line
  DrawCircleV(anchor, 4.0f, kGold);
  fillRound(box, 9, kTag);
  strokeRound(box, 9, 2.0f, kGold);
  g_.text(title.c_str(), box.x + 14, box.y + 10, 17, kText, true);
  float y = box.y + 38;
  for (const auto& [name, value] : lines) {
    g_.text(name.c_str(), box.x + 14, y + 1, 13, kDim);
    g_.text(value.c_str(), box.x + w - 14 - g_.width(value.c_str(), 14, true), y, 14, kText, true);
    y += 21;
  }
  drawTrace({box.x + 12, y + 4, w - 24, 36});
  g_.text(keys.c_str(), box.x + 14, box.y + h - 22, 12, kDim);
}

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
    // While placing, name the hole instead.
    const auto hole = pick::holeAt(model_, camera, mouse);
    if (!hole) return;
    std::string s = format::upper(holeToText(*hole));
    if (!model_.isFree(*hole)) s += "  taken";
    const float w = g_.width(s.c_str(), 13, true) + 16;
    fillRound({mouse.x + 18, mouse.y + 14, w, 22}, 6, {16, 18, 24, 215});
    g_.text(s.c_str(), mouse.x + 26, mouse.y + 18, 13, kText, true);
  } else if (const Part* p = model_.find(pick::hitAt(model_, camera, mouse).id); p && p->id != editor_.selected) {
    drawNameTag(*p, camera, false);
  }
}
