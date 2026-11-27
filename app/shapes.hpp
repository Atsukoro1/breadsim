// How each thing on the bench is drawn. Positions are in breadboard pitches;
// the board's top face is y = 0.
#pragma once

#include <algorithm>
#include <cmath>
#include <vector>

#include "bsim/board_model.hpp"
#include "gfx.hpp"

namespace shapes {

using bsim::BoardModel;
using bsim::HoleRef;
using bsim::PartKind;
using gfx::rgb;
using Rail = bsim::Breadboard::Rail;

inline Vector3 pos(const HoleRef& h) { return {float(BoardModel::x(h)), 0.0f, float(BoardModel::z(h))}; }
inline Vector3 lifted(Vector3 p, float y) { return {p.x, y, p.z}; }

inline const Color kMetal = {196, 198, 206, 255};
inline const float kMetalGloss = 0.85f;
inline const float kLeg = 0.065f;

inline Vector3 wirePoint(Vector3 a, Vector3 b, float t) {
  const float h = 1.2f + 0.3f * std::min(Vector3Distance(a, b), 12.0f);
  const Vector3 c1 = lifted(a, h), c2 = lifted(b, h);
  const float u = 1.0f - t;
  return Vector3Add(Vector3Add(Vector3Scale(a, u * u * u), Vector3Scale(c1, 3 * u * u * t)),
                    Vector3Add(Vector3Scale(c2, 3 * u * t * t), Vector3Scale(b, t * t * t)));
}

inline std::vector<Vector3> wirePath(Vector3 a, Vector3 b, int segments = 20) {
  std::vector<Vector3> pts;
  for (int i = 0; i <= segments; ++i) pts.push_back(wirePoint(a, b, float(i) / segments));
  return pts;
}

// How high a two-legged part's lead runs above the board.
inline float bodyHeight(PartKind kind) {
  switch (kind) {
    case PartKind::Capacitor: return 1.0f;
    case PartKind::Led: return 0.8f;
    case PartKind::Switch: return 0.9f;
    default: return 0.7f;
  }
}

// A radial (upright) capacitor is drawn when the legs are close together.
inline bool radialCapacitor(Vector3 a, Vector3 b) { return Vector3Distance(a, b) < 3.5f; }

inline Color wireColor(int id) {
  static const unsigned palette[] = {0xE8862A, 0x34A853, 0x4078E6, 0xEBCB3A, 0xA05AC8, 0xE8E8EC, 0x3CC3C8, 0xE86A8C};
  return rgb(palette[id % 8]);
}

inline Color bandColor(int digit) {
  static const unsigned c[] = {0x161616, 0x7A4820, 0xD42A2A, 0xEE8420, 0xEECF2A, 0x34A248,
                               0x345CD4, 0x8E3EAC, 0x848484, 0xF6F6F6, 0xCDAA3E, 0xC0C0C6};
  return rgb(c[std::clamp(digit, 0, 11)]);
}

inline const Vector3 kBatteryPlus = {-4.6f, 1.55f, -1.3f};
inline const Vector3 kBatteryMinus = {-4.6f, 1.55f, 1.3f};

struct Painter {
  gfx::Renderer& g;

  void leg(Vector3 hole, float top) { g.rod(lifted(hole, -0.35f), lifted(hole, top), kLeg, kMetal, 0.0f, kMetalGloss); }

  // Two legs up from the holes and a lead across at height h.
  void legs(Vector3 a, Vector3 b, float h) {
    leg(a, h);
    leg(b, h);
    g.rod(lifted(a, h), lifted(b, h), kLeg, kMetal, 0.0f, kMetalGloss);
    g.ball(lifted(a, h), kLeg, kMetal, 0.0f, kMetalGloss);
    g.ball(lifted(b, h), kLeg, kMetal, 0.0f, kMetalGloss);
  }

  void wire(Vector3 a, Vector3 b, Color c) {
    const std::vector<Vector3> pts = wirePath(a, b);
    // Stripped ends go into the holes; the insulation starts a little above the board.
    leg(a, 0.25f);
    leg(b, 0.25f);
    for (size_t i = 2; i + 1 < pts.size(); ++i) {
      g.rod(pts[i - 1], pts[i], 0.145f, c, 0.0f, 0.35f);
      g.ball(pts[i], 0.145f, c, 0.0f, 0.35f);
    }
    g.ball(pts[1], 0.145f, c, 0.0f, 0.35f);
    g.rod(pts[0], pts[1], kLeg, kMetal, 0.0f, kMetalGloss);
    g.rod(pts[pts.size() - 2], pts.back(), kLeg, kMetal, 0.0f, kMetalGloss);
  }

  void board(const BoardModel& model) {
    const int rows = model.rows();
    const float mid = (rows + 1) / 2.0f, length = rows + 2.0f;
    g.box({mid, -1.06f, 0}, {900.0f, 0.1f, 900.0f}, {9, 14, 22, 255}, 0.0f, 0.3f);         // bench
    // Glowing grid on the bench, brighter every fifth line.
    for (int i = -30; i <= 30; ++i) {
      const float at = 5.0f * i;
      const Color line = {0, 200, 240, (unsigned char)(i % 5 == 0 ? 70 : 26)};
      g.box({mid + at, -1.0f, 0}, {0.05f, 0.02f, 300.0f}, line, 1.0f, 0.0f);
      g.box({mid, -1.0f, at}, {300.0f, 0.02f, 0.05f}, line, 1.0f, 0.0f);
    }
    g.box({mid + 0.5f, -0.985f, 0.6f}, {length + 1.6f, 0.02f, 22.8f}, {0, 0, 0, 150});     // soft shadow
    g.box({mid, -0.55f, 0}, {length, 0.9f, 21.0f}, {214, 208, 190, 255}, 0.0f, 0.1f);      // sides
    g.box({mid, -0.06f, 0}, {length - 0.12f, 0.12f, 20.88f}, {240, 235, 219, 255}, 0.0f, 0.3f);  // top plate
    g.box({mid, -0.02f, 0}, {length - 0.12f, 0.06f, 1.1f}, {196, 189, 170, 255}, 0.0f, 0.1f);    // centre groove
    for (float z : {-6.75f, 6.75f}) g.box({mid, -0.01f, z}, {length - 0.12f, 0.04f, 0.1f}, {205, 199, 181, 255});
    const Color hole = {30, 30, 34, 255}, lip = {214, 208, 190, 255};
    auto socket = [&](Vector3 p) {
      g.box(lifted(p, 0.002f), {0.5f, 0.012f, 0.5f}, lip, 0.0f, 0.1f);
      g.box(lifted(p, 0.006f), {0.38f, 0.014f, 0.38f}, hole, 0.0f, 0.0f);
    };
    for (Rail r : {Rail::TopPlus, Rail::TopMinus, Rail::BottomPlus, Rail::BottomMinus}) {
      const bool plus = r == Rail::TopPlus || r == Rail::BottomPlus;
      const float z = float(BoardModel::z(HoleRef::power(r, 1)));
      const float stripe = z + ((z < 0) == plus ? -0.6f : 0.6f);
      g.box({mid, 0.004f, stripe}, {rows - 1.0f, 0.012f, 0.11f}, plus ? Color{214, 48, 48, 255} : Color{44, 84, 214, 255});
      for (int row = 1; row <= rows; ++row)
        if (model.exists(HoleRef::power(r, row))) socket({float(row), 0.0f, z});
    }
    for (int row = 1; row <= rows; ++row)
      for (char col = 'a'; col <= 'j'; ++col) socket(pos(HoleRef::strip(col, row)));
  }

  void battery(Vector3 plus, Vector3 minus) {
    const Vector3 c = {-4.6f, 0.0f, 0.0f};
    g.box({c.x, -0.1f, 0}, {3.2f, 1.8f, 5.2f}, {28, 28, 32, 255}, 0.0f, 0.5f);
    g.box({c.x, 0.35f, 0}, {3.24f, 0.9f, 5.24f}, {236, 168, 34, 255}, 0.0f, 0.4f);   // label
    g.box({c.x, 1.0f, 0}, {3.2f, 0.4f, 5.2f}, {150, 152, 160, 255}, 0.0f, 0.8f);     // metal top
    g.rod({c.x, 1.2f, -1.3f}, {c.x, 1.5f, -1.3f}, 0.42f, kMetal, 0.0f, kMetalGloss);  // snap terminals
    g.rod({c.x, 1.2f, 1.3f}, {c.x, 1.5f, 1.3f}, 0.55f, kMetal, 0.0f, kMetalGloss);
    wire(kBatteryPlus, plus, {214, 44, 44, 255});
    wire(kBatteryMinus, minus, {30, 30, 34, 255});
  }

  void resistor(Vector3 a, Vector3 b, double ohms) {
    legs(a, b, 0.7f);
    const Vector3 ta = lifted(a, 0.7f), tb = lifted(b, 0.7f);
    const float len = Vector3Distance(ta, tb);
    const float half = std::min(1.5f, len * 0.3f) / len;  // body is at most 3 pitches long
    const Vector3 b0 = Vector3Lerp(ta, tb, 0.5f - half), b1 = Vector3Lerp(ta, tb, 0.5f + half);
    const Color body = {218, 190, 148, 255};
    g.rod(b0, b1, 0.33f, body, 0.0f, 0.4f);
    // The "dog bone": wider caps at both ends.
    for (const auto& [from, to] : {std::pair{0.0f, 0.2f}, std::pair{0.8f, 1.0f}}) {
      g.rod(Vector3Lerp(b0, b1, from), Vector3Lerp(b0, b1, to), 0.40f, body, 0.0f, 0.4f);
    }
    g.ball(b0, 0.40f, body, 0.0f, 0.4f);
    g.ball(b1, 0.40f, body, 0.0f, 0.4f);
    // Two digits and a multiplier; gold and silver stand for x0.1 and x0.01.
    const int exponent = int(std::floor(std::log10(ohms) + 1e-9)) - 1;
    const int digits = int(std::lround(ohms / std::pow(10.0, exponent)));
    const int bands[] = {digits / 10, digits % 10, exponent >= 0 ? exponent : (exponent == -1 ? 10 : 11)};
    g.rod(Vector3Lerp(b0, b1, 0.06f), Vector3Lerp(b0, b1, 0.14f), 0.415f, bandColor(bands[0]), 0.0f, 0.4f);
    g.rod(Vector3Lerp(b0, b1, 0.30f), Vector3Lerp(b0, b1, 0.38f), 0.345f, bandColor(bands[1]), 0.0f, 0.4f);
    g.rod(Vector3Lerp(b0, b1, 0.46f), Vector3Lerp(b0, b1, 0.54f), 0.345f, bandColor(bands[2]), 0.0f, 0.4f);
    g.rod(Vector3Lerp(b0, b1, 0.86f), Vector3Lerp(b0, b1, 0.94f), 0.415f, bandColor(10), 0.0f, 0.7f);  // tolerance
  }

  void diode(Vector3 a, Vector3 b, unsigned color, bool burnt) {
    legs(a, b, 0.7f);
    const Vector3 ta = lifted(a, 0.7f), tb = lifted(b, 0.7f);
    const float len = Vector3Distance(ta, tb);
    const float half = std::min(1.0f, len * 0.25f) / len;
    const Vector3 b0 = Vector3Lerp(ta, tb, 0.5f - half), b1 = Vector3Lerp(ta, tb, 0.5f + half);
    const bool dark = ((color >> 16) & 0xFF) + ((color >> 8) & 0xFF) + (color & 0xFF) < 200;
    const Color body = burnt ? Color{22, 18, 16, 255} : rgb(color);
    g.rod(b0, b1, 0.30f, body, 0.0f, dark ? 0.3f : 0.75f);
    g.ball(b0, 0.30f, body, 0.0f, dark ? 0.3f : 0.75f);
    g.ball(b1, 0.30f, body, 0.0f, dark ? 0.3f : 0.75f);
    g.rod(Vector3Lerp(b0, b1, 0.74f), Vector3Lerp(b0, b1, 0.9f), 0.315f,
          dark ? Color{214, 214, 220, 255} : Color{22, 22, 24, 255}, 0.0f, 0.3f);  // cathode band
  }

  void capacitor(Vector3 a, Vector3 b, double farads) {
    const Color can = {34, 42, 92, 255}, stripe = {178, 186, 214, 255};
    const float size = float(std::clamp(0.62 + 0.12 * std::log10(std::max(farads, 1e-6) / 1e-6), 0.55, 1.05));
    if (radialCapacitor(a, b)) {
      // Upright can standing over its two legs.
      const Vector3 mid = Vector3Lerp(a, b, 0.5f);
      const float r = std::max(size, Vector3Distance(a, b) * 0.5f + 0.15f), h = 1.4f + size * 1.4f;
      leg(a, 0.4f);
      leg(b, 0.4f);
      g.rod(lifted(mid, 0.3f), lifted(mid, 0.3f + h), r, can, 0.0f, 0.55f);
      g.rod(lifted(mid, 0.3f + h), lifted(mid, 0.34f + h), r * 0.93f, {186, 188, 196, 255}, 0.0f, kMetalGloss);
      g.rod(lifted(mid, 0.3f), lifted(mid, 0.36f), r * 1.01f, {20, 20, 24, 255});
      const Vector3 toB = Vector3Normalize(Vector3Subtract(b, a));
      g.boxAlong(Vector3Add(mid, Vector3Scale(toB, r * 0.5f)), Vector3Add(mid, Vector3Scale(toB, r * 1.02f)), 0.3f + h * 0.5f,
                 {r * 0.5f, h * 0.9f, r * 0.75f}, stripe, 0.3f);  // minus stripe, on the b side
      return;
    }
    // Axial can lying between its two holes.
    legs(a, b, 1.0f);
    const Vector3 ta = lifted(a, 1.0f), tb = lifted(b, 1.0f);
    const float len = Vector3Distance(ta, tb);
    const float half = std::min(2.2f, len * 0.35f) / len;
    const Vector3 b0 = Vector3Lerp(ta, tb, 0.5f - half), b1 = Vector3Lerp(ta, tb, 0.5f + half);
    g.rod(b0, b1, 0.78f, can, 0.0f, 0.55f);
    g.rod(b0, Vector3Lerp(b0, b1, 0.07f), 0.8f, {186, 188, 196, 255}, 0.0f, kMetalGloss);
    g.rod(Vector3Lerp(b0, b1, 0.1f), Vector3Lerp(b0, b1, 0.14f), 0.72f, {20, 20, 24, 255});  // crimp
    g.rod(Vector3Lerp(b0, b1, 0.7f), Vector3Lerp(b0, b1, 0.82f), 0.79f, stripe, 0.0f, 0.3f);  // minus stripe
  }

  // The parts of an LED you cannot see through: legs, rim, and the die inside.
  void ledBase(Vector3 a, Vector3 b, unsigned color, float brightness, bool burnt) {
    const Vector3 mid = Vector3Lerp(a, b, 0.5f);
    leg(a, 0.75f);
    leg(b, 0.75f);
    g.rod(lifted(a, 0.75f), lifted(b, 0.75f), kLeg, kMetal, 0.0f, kMetalGloss);
    const Color tint = burnt ? Color{40, 32, 30, 255} : rgb(color, 0.45f + 0.55f * brightness);
    g.rod(lifted(mid, 0.7f), lifted(mid, 0.86f), 0.84f, tint, brightness * 0.6f, 0.5f);  // flange
    const Color die = burnt ? Color{16, 14, 14, 255} : rgb(color, 0.5f + 0.5f * brightness);
    g.rod(lifted(mid, 0.86f), lifted(mid, 1.25f), 0.2f, {150, 150, 156, 255}, 0.0f, kMetalGloss);  // reflector post
    g.ball(lifted(mid, 1.3f), 0.26f, die, brightness, 0.2f);
  }

  // The coloured epoxy: drawn after everything opaque, since it is see-through.
  void ledLens(Vector3 a, Vector3 b, unsigned color, float brightness, bool burnt) {
    const Vector3 mid = Vector3Lerp(a, b, 0.5f);
    Color c = burnt ? Color{46, 38, 36, 235} : rgb(color, 0.55f + 0.45f * brightness, (unsigned char)(150 + 70 * brightness));
    g.rod(lifted(mid, 0.86f), lifted(mid, 1.75f), 0.7f, c, brightness * 0.7f, 0.9f);
    g.halfBall(lifted(mid, 1.75f), 0.7f, c, brightness * 0.7f, 0.9f);
  }

  void ledGlow(Vector3 a, Vector3 b, unsigned color, float brightness) {
    if (brightness < 0.01f) return;
    const Vector3 centre = lifted(Vector3Lerp(a, b, 0.5f), 1.5f);
    for (int i = 1; i <= 12; ++i)
      g.ball(centre, 0.75f + 0.25f * i * brightness, rgb(color, 1.0f, (unsigned char)(15 * brightness)), 1.0f, 0.0f);
    // A pool of light on the board underneath.
    g.rod(lifted(Vector3Lerp(a, b, 0.5f), 0.03f), lifted(Vector3Lerp(a, b, 0.5f), 0.04f), 2.4f * brightness + 0.6f,
          rgb(color, 1.0f, (unsigned char)(34 * brightness)), 1.0f, 0.0f);
  }

  // Tactile push button.
  void toggle(Vector3 a, Vector3 b, bool closed) {
    const Vector3 mid = Vector3Lerp(a, b, 0.5f);
    leg(a, 0.3f);
    leg(b, 0.3f);
    const float len = Vector3Distance(a, b) + 0.7f;
    g.boxAlong(a, b, 0.48f, {len, 0.8f, 2.3f}, {32, 33, 38, 255}, 0.35f);
    g.boxAlong(a, b, 0.9f, {len - 0.15f, 0.06f, 2.15f}, {176, 178, 186, 255}, kMetalGloss);  // top plate
    const float top = closed ? 1.05f : 1.4f;
    g.rod(lifted(mid, 0.9f), lifted(mid, top), 0.62f, closed ? Color{52, 196, 92, 255} : Color{214, 60, 60, 255}, 0.0f, 0.5f);
  }

  void transistor(Vector3 a, Vector3 m, Vector3 b) {
    // TO-92: a black D-shaped body above the middle leg; the outer legs bend in to meet it.
    const Vector3 along = Vector3Normalize(Vector3Subtract(b, a));
    const Vector3 side = {-along.z, 0.0f, along.x};
    for (const Vector3& hole : {a, m, b}) {
      const Vector3 knee = lifted(hole, 0.35f), top = lifted(Vector3Lerp(hole, m, 0.6f), 1.0f);
      leg(hole, 0.35f);
      g.rod(knee, top, kLeg, kMetal, 0.0f, kMetalGloss);
      g.ball(knee, kLeg, kMetal, 0.0f, kMetalGloss);
    }
    g.dPrism(lifted(m, 0.95f), 0.92f, 1.35f, side, {24, 24, 27, 255}, 0.45f);
  }

  // TO-220 power package: a black block on three straight legs, with a metal tab behind it.
  void powerTransistor(Vector3 a, Vector3 m, Vector3 b) {
    const Vector3 along = Vector3Normalize(Vector3Subtract(b, a));
    const Vector3 back = {-along.z, 0.0f, along.x};
    for (const Vector3& hole : {a, m, b}) leg(hole, 1.0f);
    const Vector3 ea = Vector3Subtract(a, Vector3Scale(along, 0.55f)), eb = Vector3Add(b, Vector3Scale(along, 0.55f));
    g.boxAlong(ea, eb, 2.0f, {3.1f, 2.1f, 0.95f}, {22, 22, 25, 255}, 0.4f);
    const Vector3 ta = Vector3Add(ea, Vector3Scale(back, 0.5f)), tb = Vector3Add(eb, Vector3Scale(back, 0.5f));
    g.boxAlong(ta, tb, 2.75f, {3.1f, 3.6f, 0.14f}, {186, 188, 196, 255}, kMetalGloss);
    const Vector3 hole = Vector3Add(lifted(m, 3.95f), Vector3Scale(back, 0.5f));
    g.rod(Vector3Subtract(hole, Vector3Scale(back, 0.09f)), Vector3Add(hole, Vector3Scale(back, 0.09f)), 0.36f, {14, 16, 20, 255});
  }

  // Square trimmer with a slotted knob.
  void potentiometer(Vector3 a, Vector3 m, Vector3 b, float position) {
    for (const Vector3& hole : {a, m, b}) leg(hole, 0.4f);
    g.boxAlong(a, b, 0.95f, {3.1f, 1.1f, 3.1f}, {36, 92, 178, 255}, 0.5f);
    g.rod(lifted(m, 1.5f), lifted(m, 1.56f), 1.25f, {210, 212, 218, 255}, 0.0f, kMetalGloss);
    g.rod(lifted(m, 1.56f), lifted(m, 1.9f), 0.95f, {238, 238, 232, 255}, 0.0f, 0.4f);
    // The slot turns through 270 degrees, from leg a round to leg b.
    const Vector3 along = Vector3Normalize(Vector3Subtract(b, a));
    const float angle = (-135.0f + 270.0f * position) * DEG2RAD;
    const Vector3 dir = Vector3RotateByAxisAngle(Vector3Negate(along), {0, 1, 0}, -angle - PI / 2.0f);
    const Vector3 hub = lifted(m, 1.93f);
    g.boxAlong(Vector3Subtract(hub, dir), Vector3Add(hub, dir), 1.93f, {1.7f, 0.08f, 0.22f}, {46, 46, 52, 255}, 0.1f);
    g.ball(Vector3Add(hub, Vector3Scale(dir, 0.72f)), 0.12f, {232, 80, 60, 255});  // pointer end
  }

  void marker(const HoleRef& h, Color c) { g.box(lifted(pos(h), 0.03f), {0.74f, 0.03f, 0.74f}, c, 1.0f, 0.0f); }
};

}  // namespace shapes
