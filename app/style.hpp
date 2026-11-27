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
