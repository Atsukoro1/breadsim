// The look of the HUD: its colours and the two shapes everything is made of.
#pragma once

#include <algorithm>
#include <string>

#include <raylib.h>

namespace ui {

inline const Color kSlot = {18, 20, 26, 225}, kSlotEdge = {84, 90, 104, 255};
inline const Color kGold = {255, 204, 72, 255};
inline const Color kText = {244, 245, 248, 255}, kDim = {186, 190, 200, 255};
inline const Color kWarn = {255, 120, 84, 255}, kGood = {126, 232, 150, 255};
inline const Color kShadow = {0, 0, 0, 170};
inline const Color kTag = {16, 18, 24, 236};  // the dark plate behind floating text

// The window is a menu bar on top, the parts on the left, the inspector on the
// right, a status bar at the bottom, and the bench in what is left.
// Sizes as in compact CAD and EDA tools: a 30 px bar, narrow docked panels, a 20 px status bar.
// Either panel can be hidden (View menu, Ctrl+B and Ctrl+I), giving its room to the bench.
inline constexpr float kTopBar = 30.0f, kLeftWidth = 212.0f, kRightWidth = 236.0f, kStatusBar = 20.0f;
inline bool showParts = true, showInspector = true;
inline float leftWidth() { return showParts ? kLeftWidth : 0.0f; }
inline float rightWidth() { return showInspector ? kRightWidth : 0.0f; }
inline const Color kPanel = {28, 30, 36, 255}, kPanelEdge = {54, 58, 68, 255}, kRaised = {40, 43, 52, 255};
inline const Color kHover = {52, 56, 68, 255}, kAccent = {96, 162, 255, 255}, kFaint = {128, 134, 148, 255};

inline Rectangle leftPanel() { return {0, kTopBar, leftWidth(), float(GetScreenHeight()) - kTopBar - kStatusBar}; }
inline Rectangle rightPanel() {
  return {float(GetScreenWidth()) - rightWidth(), kTopBar, rightWidth(), float(GetScreenHeight()) - kTopBar - kStatusBar};
}
inline Rectangle viewport() {
  return {leftWidth(), kTopBar, float(GetScreenWidth()) - leftWidth() - rightWidth(), float(GetScreenHeight()) - kTopBar - kStatusBar};
}

// The colour that stands for a voltage in the voltage view: grey-blue at 0 V, through violet, to hot orange at the battery's 9 V.
inline Color voltColor(double volts, unsigned char alpha = 255) {
  const float t = float(std::clamp(volts / 9.0, 0.0, 1.0));
  const float stops[3][3] = {{70, 96, 150}, {176, 84, 214}, {255, 132, 48}};
  const int i = t < 0.5f ? 0 : 1;
  const float u = (t - 0.5f * i) * 2.0f;
  auto mix = [&](int k) { return (unsigned char)(stops[i][k] + (stops[i + 1][k] - stops[i][k]) * u); };
  return {mix(0), mix(1), mix(2), alpha};
}

inline void fillRound(Rectangle r, float radius, Color c) {
  DrawRectangleRounded(r, std::min(1.0f, 2.0f * radius / std::min(r.width, r.height)), 8, c);
}
inline void strokeRound(Rectangle r, float radius, float thick, Color c) {
  DrawRectangleRoundedLinesEx(r, std::min(1.0f, 2.0f * radius / std::min(r.width, r.height)), 8, thick, c);
}
inline bool hot(Rectangle r) { return CheckCollisionPointRec(GetMousePosition(), r); }
inline Vector2 centre(Rectangle r) { return {r.x + r.width / 2, r.y + r.height / 2}; }

// A message shown for a few seconds at the top of the screen.
struct Toast {
  std::string text;
  Color color = kGood;
  double until = 0.0;

  void say(const std::string& message, Color c = kGood) {
    text = message;
    color = c;
    until = GetTime() + 4.0;
  }
  bool showing() const { return GetTime() < until; }
};

}  // namespace ui
