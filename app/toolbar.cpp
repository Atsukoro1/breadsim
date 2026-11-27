#include "toolbar.hpp"

#include <algorithm>
#include <cmath>

#include "bsim/board/examples.hpp"
#include "format.hpp"
#include "style.hpp"

using namespace ui;

namespace {
constexpr float kItemHeight = 22.0f, kMenusStart = 86.0f, kButton = 26.0f, kFont = 12.0f;

std::string clock(double seconds) {
  if (seconds < 1.0) return TextFormat("%.1f ms", seconds * 1e3);
  if (seconds < 100.0) return TextFormat("%.2f s", seconds);
  return TextFormat("%d:%02d", int(seconds) / 60, int(seconds) % 60);
}
}  // namespace

const char* Toolbar::speedLabel(int speed) {
  static const char* const labels[kSpeeds] = {"1x", "1/10", "1/100"};
  return labels[std::clamp(speed, 0, kSpeeds - 1)];
}

std::vector<Toolbar::Menu> Toolbar::menus() const {
  using A = Action;
  const State& s = state_;
  std::vector<Menu> list = {
      {"File", {{"New bench", "", A::New}, {"Open saved bench", "F9", A::Open}, {"Save bench", "F5", A::Save}}},
      {"Edit",
       {{"Undo", "Ctrl+Z", A::Undo, -1, false, s.canUndo},
        {"Redo", "Ctrl+Y", A::Redo, -1, false, s.canRedo},
        {"Duplicate", "Ctrl+D", A::Duplicate, -1, false, s.hasSelection, true},
        {"Flip", "F", A::Flip, -1, false, s.hasSelection},
        {"Delete", "Del", A::Remove, -1, false, s.hasSelection},
        {"Find a part", "Ctrl+F", A::FindPart, -1, false, true, true}}},
      {"View",
       {{"Current flow", "C", A::Flow, -1, s.flow},
        {"  as electrons", "", A::Electrons, -1, s.electrons, s.flow},
        {"Voltage colours", "V", A::Voltage, -1, s.voltage},
        {"Pin labels", "L", A::PinLabels, -1, s.pinLabels},
        {"Oscilloscope", "O / Ctrl+J", A::Scope, -1, s.scope},
        {"Sound", "M", A::Sound, -1, s.sound, s.hasSound, true},
        {"Parts panel", "Ctrl+B", A::PartsPanel, -1, s.partsPanel, true, true},
        {"Inspector", "Ctrl+I", A::Inspector, -1, s.inspector},
        {"Reset the view", "Home", A::ResetView, -1, false, true, true},
        {"Look from above", "", A::TopView}}},
      {"Simulate",
       {{s.paused ? "Run" : "Pause", "P", A::Pause},
        {"Step 1 ms", "N", A::Step, -1, false, s.paused},
        {"Full speed", "=", A::Speed, 0, s.speed == 0, true, true},
        {"1/10 speed", "-", A::Speed, 1, s.speed == 1},
        {"1/100 speed", "-", A::Speed, 2, s.speed == 2}}},
      {"Examples", {}},
  };
#ifndef __EMSCRIPTEN__
  list[0].items.push_back({"Quit", "", A::Quit, -1, false, true, true});  // a browser tab is closed, not quit
#endif
  const std::vector<bsim::Example>& all = bsim::examples();
  for (int i = 0; i < int(all.size()); ++i) list.back().items.push_back({all[i].title, "", A::Example, i});

  float x = kMenusStart;
  for (Menu& m : list) {
    const float w = g_.width(m.title, kFont) + 16.0f;
    m.r = {x, 4, w, kTopBar - 8};
    x += w;
  }
  return list;
}

std::vector<Toolbar::Button> Toolbar::buttons() const {
  using A = Action;
  using I = Icon;
  std::vector<Button> b = {
      {A::Tool, 0, I::Select, "Select and move  (1)", "", true},
      {A::Tool, 1, I::Wire, "Jumper wire  (2)"},
      {A::Tool, 2, I::Erase, "Erase  (3)"},
      {A::Undo, -1, I::Undo, "Undo  (Ctrl+Z)", "", true},
      {A::Redo, -1, I::Redo, "Redo  (Ctrl+Y)"},
      {A::Pause, -1, state_.paused ? I::Run : I::Pause, state_.paused ? "Run  (P)" : "Pause  (P)", "", true},
      {A::Step, -1, I::Step, "Step 1 ms while paused  (N)"},
      {A::Speed, -1, I::Text, "Simulation speed  (- and =)", speedLabel(state_.speed)},
  };
  const std::vector<Menu> m = menus();
  float x = m.back().r.x + m.back().r.width + 6.0f;
  for (Button& one : b) {
    if (one.gapBefore) x += 11.0f;
    const float w = one.icon == I::Text ? std::max(kButton, g_.width(one.label, kFont, true) + 12.0f) : kButton;
    one.r = {x, 4, w, kTopBar - 8};
    x += w + 2.0f;
  }
  // The panel switches sit at the far right, as in most CAD tools.
  const float W = float(GetScreenWidth());
  b.push_back({A::PartsPanel, -1, I::LeftPanel, "Parts panel  (Ctrl+B)", "", false, {W - 2 * kButton - 8, 4, kButton, kTopBar - 8}});
  b.push_back({A::Inspector, -1, I::RightPanel, "Inspector  (Ctrl+I)", "", false, {W - kButton - 6, 4, kButton, kTopBar - 8}});
  return b;
}

void Toolbar::drawIcon(Icon icon, Rectangle r, Color ink) const {
  using I = Icon;
  const Vector2 c = centre(r);
  switch (icon) {
    case I::Select: {  // a pointer
      const Vector2 tip = {c.x - 4, c.y - 7};
      DrawTriangle(tip, {tip.x, tip.y + 13}, {tip.x + 9, tip.y + 9}, ink);
      DrawTriangle(tip, {tip.x + 9, tip.y + 9}, {tip.x, tip.y + 13}, ink);
      DrawLineEx({tip.x + 4, tip.y + 9}, {tip.x + 7, tip.y + 15}, 2.2f, ink);
      break;
    }
    case I::Wire:  // a jumper wire: an arch with its two legs
      DrawRing({c.x, c.y + 4}, 5.0f, 6.6f, 180, 360, 16, ink);
      DrawRectangleRec({c.x - 6.6f, c.y + 4, 1.6f, 4}, ink);
      DrawRectangleRec({c.x + 5.0f, c.y + 4, 1.6f, 4}, ink);
      break;
    case I::Erase:  // an eraser, tipped over
      DrawLineEx({c.x - 6, c.y + 5}, {c.x + 2, c.y - 3}, 5.0f, ink);
      DrawLineEx({c.x + 2, c.y - 3}, {c.x + 5, c.y - 6}, 5.0f, {ink.r, ink.g, ink.b, 150});
      DrawLineEx({c.x - 7, c.y + 7}, {c.x + 7, c.y + 7}, 1.2f, ink);
      break;
    case I::Undo:
    case I::Redo: {  // a curved arrow
      const float s = icon == I::Undo ? 1.0f : -1.0f;
      DrawRing({c.x, c.y + 1}, 4.0f, 5.6f, icon == I::Undo ? 200 : -20, icon == I::Undo ? 380 : 160, 16, ink);
      const Vector2 end = {c.x - s * 4.8f, c.y - 1};
      DrawTriangle({end.x - s * 3.6f, end.y}, {end.x + s * 3.6f, end.y}, {end.x, end.y + 4.5f}, ink);
      DrawTriangle({end.x + s * 3.6f, end.y}, {end.x - s * 3.6f, end.y}, {end.x, end.y + 4.5f}, ink);
      break;
    }
    case I::Run: DrawTriangle({c.x - 4, c.y - 6}, {c.x - 4, c.y + 6}, {c.x + 6, c.y}, ink); break;
    case I::Pause:
      DrawRectangleRec({c.x - 5, c.y - 6, 3.5f, 12}, ink);
      DrawRectangleRec({c.x + 1.5f, c.y - 6, 3.5f, 12}, ink);
      break;
    case I::Step:
      DrawTriangle({c.x - 6, c.y - 6}, {c.x - 6, c.y + 6}, {c.x + 3, c.y}, ink);
      DrawRectangleRec({c.x + 3.5f, c.y - 6, 2.5f, 12}, ink);
      break;
    case I::LeftPanel:
    case I::RightPanel: {  // a window with one side filled
      const Rectangle w = {c.x - 7, c.y - 6, 14, 12};
      DrawRectangleLinesEx(w, 1.3f, ink);
      DrawRectangleRec(icon == I::LeftPanel ? Rectangle{w.x, w.y, 5, w.height} : Rectangle{w.x + w.width - 5, w.y, 5, w.height}, ink);
      break;
    }
    case I::Text: break;
  }
}

Rectangle Toolbar::dropRect(const Menu& menu) const {
  float w = 150.0f;
  for (const Item& item : menu.items) w = std::max(w, g_.width(item.label.c_str(), kFont) + g_.width(item.key, 11) + 70.0f);
  return {menu.r.x, kTopBar, w, kItemHeight * float(menu.items.size()) + 8.0f};
}

Rectangle Toolbar::itemRect(const Menu& menu, int i) const {
  const Rectangle d = dropRect(menu);
  return {d.x + 4, d.y + 4 + kItemHeight * float(i), d.width - 8, kItemHeight};
}

void Toolbar::openMenu(const char* title) {
  const std::vector<Menu> m = menus();
  for (int i = 0; i < int(m.size()); ++i)
    if (TextIsEqual(m[i].title, title)) open_ = i;
}

bool Toolbar::captures(Vector2 mouse) const { return open_ >= 0 || mouse.y < kTopBar; }

Toolbar::Choice Toolbar::click(Vector2 mouse) {
  const std::vector<Menu> m = menus();
  for (int i = 0; i < int(m.size()); ++i)
    if (CheckCollisionPointRec(mouse, m[i].r)) {
      open_ = open_ == i ? -1 : i;
      return {};
    }
  if (open_ >= 0) {
    const Menu& menu = m[size_t(open_)];
    open_ = -1;  // any click puts the menu away
    for (int i = 0; i < int(menu.items.size()); ++i)
      if (CheckCollisionPointRec(mouse, itemRect(menu, i)) && menu.items[size_t(i)].enabled)
        return {menu.items[size_t(i)].action, menu.items[size_t(i)].arg};
    return {};
  }
  for (const Button& b : buttons())
    if (CheckCollisionPointRec(mouse, b.r)) return {b.action, b.arg};
  return {};
}

void Toolbar::draw(const State& state) {
  state_ = state;
  using A = Action;
  const float W = float(GetScreenWidth());
  DrawRectangleRec({0, 0, W, kTopBar}, kPanel);
  DrawRectangleRec({0, kTopBar - 1, W, 1}, kPanelEdge);
  g_.text("breadsim", 12, 8, 13, kText, true);

  const std::vector<Menu> list = menus();
  for (int i = 0; i < int(list.size()); ++i) {
    const Menu& m = list[size_t(i)];
    if (open_ >= 0 && open_ != i && hot(m.r)) open_ = i;  // slide along the bar with a menu down
    if (open_ == i || hot(m.r)) fillRound(m.r, 4, open_ == i ? kHover : kRaised);
    g_.text(m.title, m.r.x + 8, m.r.y + 5, kFont, kText);
  }

  const char* tip = nullptr;
  Rectangle tipOf{};
  float clockAt = 0.0f;
  for (const Button& b : buttons()) {
    const bool enabled = (b.action != A::Step || state.paused) && (b.action != A::Undo || state.canUndo) &&
                         (b.action != A::Redo || state.canRedo);
    const bool on = (b.action == A::Tool && b.arg == state.tool) || (b.action == A::Speed && state.speed != 0) ||
                    (b.action == A::PartsPanel && state.partsPanel) || (b.action == A::Inspector && state.inspector);
    const bool over = open_ < 0 && hot(b.r);
    if (over) tip = b.tip, tipOf = b.r;
    if (b.gapBefore) DrawRectangleRec({b.r.x - 6, 8, 1, kTopBar - 16}, kPanelEdge);
    if (on) fillRound(b.r, 4, {96, 162, 255, 52});
    else if (over && enabled) fillRound(b.r, 4, kRaised);
    const Color ink = !enabled ? Color{90, 94, 106, 255} : on ? Color{170, 204, 255, 255} : kDim;
    if (b.icon == Icon::Text) g_.text(b.label, centre(b.r).x - g_.width(b.label, kFont, true) / 2, b.r.y + 5, kFont, ink, true);
    else drawIcon(b.icon, b.r, ink);
    if (b.action == A::Speed) clockAt = b.r.x + b.r.width + 10;
  }
  g_.text(clock(state.seconds).c_str(), clockAt, 9, 11, kFaint);

  // The battery, left of the panel switches: what it supplies, and a meter from 10 uA to 10 A on a log scale.
  const double amps = std::fabs(state.batteryAmps);
  const Color tone = amps > 1.0 ? kWarn : amps > 0.1 ? kGold : kGood;
  const std::string reading = "9 V  " + format::amps(state.batteryAmps);
  const float meter = 44.0f, x = W - 2 * kButton - 26 - meter;
  const float level = float(std::clamp((std::log10(std::max(amps, 1e-5)) + 5.0) / 6.0, 0.0, 1.0));
  fillRound({x, 13, meter, 4}, 2, {52, 56, 66, 255});
  if (level > 0.02f) fillRound({x, 13, meter * level, 4}, 2, tone);
  const float readingX = x - 8 - g_.width(reading.c_str(), 11);
  if (readingX > clockAt + 70) g_.text(reading.c_str(), readingX, 9, 11, kDim);

  if (open_ >= 0) {
    const Menu& m = list[size_t(open_)];
    const Rectangle d = dropRect(m);
    DrawRectangleRec({d.x + 3, d.y + 4, d.width, d.height}, {0, 0, 0, 90});
    DrawRectangleRec(d, {34, 36, 44, 255});
    DrawRectangleLinesEx(d, 1.0f, kPanelEdge);
    for (int i = 0; i < int(m.items.size()); ++i) {
      const Item& item = m.items[size_t(i)];
      const Rectangle r = itemRect(m, i);
      if (item.lineAbove) DrawRectangleRec({d.x + 1, r.y, d.width - 2, 1}, kPanelEdge);
      if (item.enabled && hot(r)) fillRound(r, 3, {96, 162, 255, 70});
      const Color ink = item.enabled ? kText : Color{104, 108, 120, 255};
      if (item.checked) {  // a tick
        DrawLineEx({r.x + 8, r.y + 11}, {r.x + 11, r.y + 14}, 1.8f, kAccent);
        DrawLineEx({r.x + 11, r.y + 14}, {r.x + 17, r.y + 7}, 1.8f, kAccent);
      }
      g_.text(item.label.c_str(), r.x + 24, r.y + 5, kFont, ink);
      g_.text(item.key, r.x + r.width - 8 - g_.width(item.key, 11), r.y + 6, 11, kFaint);
    }
  } else if (tip) {
    const float w = g_.width(tip, 11) + 14;
    const float tx = std::clamp(tipOf.x + tipOf.width / 2 - w / 2, 4.0f, W - w - 4);
    fillRound({tx, kTopBar + 4, w, 20}, 4, kTag);
    g_.text(tip, tx + 7, kTopBar + 8, 11, kText);
  }
}
