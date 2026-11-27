#include "toolbar.hpp"

#include <algorithm>
#include <cmath>

#include "bsim/board/examples.hpp"
#include "format.hpp"
#include "style.hpp"

using namespace ui;

namespace {
constexpr float kItemHeight = 26.0f, kMenusStart = 104.0f;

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
        {"Oscilloscope", "O", A::Scope, -1, s.scope},
        {"Sound", "M", A::Sound, -1, s.sound, s.hasSound, true}}},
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
    const float w = g_.width(m.title, 13) + 20.0f;
    m.r = {x, 5, w, kTopBar - 10};
    x += w;
  }
  return list;
}

std::vector<Toolbar::Button> Toolbar::buttons() const {
  using A = Action;
  std::vector<Button> b = {
      {A::Tool, 0, "Select", "Select and move parts  (1)"},
      {A::Tool, 1, "Wire", "Place jumper wires  (2)"},
      {A::Tool, 2, "Erase", "Click parts to remove them  (3)"},
      {A::Pause, -1, "", state_.paused ? "Run  (P)" : "Pause  (P)"},
      {A::Step, -1, "", "Step 1 ms while paused  (N)"},
      {A::Speed, -1, speedLabel(state_.speed), "Simulation speed  (- and =)"},
  };
  const std::vector<Menu> m = menus();
  float x = m.back().r.x + m.back().r.width + 22.0f;
  for (Button& one : b) {
    const float w = one.label[0] ? g_.width(one.label, 13, true) + 20.0f : 32.0f;
    if (one.action == A::Pause) x += 18.0f;  // a gap between the tools and the clock
    one.r = {x, 6, std::max(w, one.action == A::Speed ? 52.0f : 0.0f), kTopBar - 12};
    x += one.r.width + 3.0f;
  }
  return b;
}

Rectangle Toolbar::dropRect(const Menu& menu) const {
  float w = 150.0f;
  for (const Item& item : menu.items) w = std::max(w, g_.width(item.label.c_str(), 13) + g_.width(item.key, 12) + 78.0f);
  return {menu.r.x, kTopBar, w, kItemHeight * float(menu.items.size()) + 10.0f};
}

Rectangle Toolbar::itemRect(const Menu& menu, int i) const {
  const Rectangle d = dropRect(menu);
  return {d.x + 4, d.y + 5 + kItemHeight * float(i), d.width - 8, kItemHeight};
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
  g_.text("breadsim", 14, 10, 16, kText, true);

  const std::vector<Menu> list = menus();
  for (int i = 0; i < int(list.size()); ++i) {
    const Menu& m = list[size_t(i)];
    if (open_ >= 0 && open_ != i && hot(m.r)) open_ = i;  // slide along the bar with a menu down
    if (open_ == i || hot(m.r)) fillRound(m.r, 5, open_ == i ? kHover : kRaised);
    g_.text(m.title, m.r.x + 10, m.r.y + 7, 13, kText);
  }

  const char* tip = nullptr;
  Rectangle tipOf{};
  for (const Button& b : buttons()) {
    const bool enabled = b.action != A::Step || state.paused;
    const bool on = (b.action == A::Tool && b.arg == state.tool) || (b.action == A::Pause && state.paused) ||
                    (b.action == A::Speed && state.speed != 0);
    const bool over = open_ < 0 && hot(b.r);
    if (over) tip = b.tip, tipOf = b.r;
    if (on) fillRound(b.r, 5, {96, 162, 255, 60});
    else if (over && enabled) fillRound(b.r, 5, kRaised);
    if (on) strokeRound(b.r, 5, 1.0f, kAccent);
    const Color ink = !enabled ? Color{96, 100, 112, 255} : kText;
    const Vector2 c = centre(b.r);
    if (b.action == A::Pause && state.paused) {  // paused: offer "run"
      DrawTriangle({c.x - 5, c.y - 7}, {c.x - 5, c.y + 7}, {c.x + 7, c.y}, ink);
    } else if (b.action == A::Pause) {
      DrawRectangleRec({c.x - 6, c.y - 7, 4, 14}, ink);
      DrawRectangleRec({c.x + 2, c.y - 7, 4, 14}, ink);
    } else if (b.action == A::Step) {
      DrawTriangle({c.x - 7, c.y - 7}, {c.x - 7, c.y + 7}, {c.x + 3, c.y}, ink);
      DrawRectangleRec({c.x + 4, c.y - 7, 3, 14}, ink);
    } else {
      g_.text(b.label, c.x - g_.width(b.label, 13, on) / 2, c.y - 7, 13, ink, on);
    }
    if (b.action == A::Speed) {
      const std::string time = clock(state.seconds);
      g_.text(time.c_str(), b.r.x + b.r.width + 12, c.y - 7, 13, kDim);
    }
  }

  // The battery, at the right: what it supplies, and a meter from 10 uA to 10 A on a log scale.
  const double amps = std::fabs(state.batteryAmps);
  const Color tone = amps > 1.0 ? kWarn : amps > 0.1 ? kGold : kGood;
  const std::string reading = "9 V   " + format::amps(state.batteryAmps);
  const float meter = 70.0f, x = W - 14 - meter;
  const float level = float(std::clamp((std::log10(std::max(amps, 1e-5)) + 5.0) / 6.0, 0.0, 1.0));
  fillRound({x, 16, meter, 6}, 3, {52, 56, 66, 255});
  if (level > 0.02f) fillRound({x, 16, meter * level, 6}, 3, tone);
  if (x - 12 - g_.width(reading.c_str(), 13, true) > buttons().back().r.x + 150)
    g_.text(reading.c_str(), x - 12 - g_.width(reading.c_str(), 13, true), 12, 13, kText, true);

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
      if (item.enabled && hot(r)) fillRound(r, 4, {96, 162, 255, 70});
      const Color ink = item.enabled ? kText : Color{104, 108, 120, 255};
      if (item.checked) {  // a tick
        DrawLineEx({r.x + 9, r.y + 13}, {r.x + 13, r.y + 17}, 2.0f, kAccent);
        DrawLineEx({r.x + 13, r.y + 17}, {r.x + 20, r.y + 8}, 2.0f, kAccent);
      }
      g_.text(item.label.c_str(), r.x + 28, r.y + 6, 13, ink);
      g_.text(item.key, r.x + r.width - 10 - g_.width(item.key, 12), r.y + 7, 12, kFaint);
    }
  } else if (tip) {
    const float w = g_.width(tip, 12) + 18;
    const float tx = std::clamp(tipOf.x + tipOf.width / 2 - w / 2, 8.0f, W - w - 8);
    fillRound({tx, kTopBar + 6, w, 24}, 5, kTag);
    g_.text(tip, tx + 9, kTopBar + 12, 12, kText);
  }
}
