// How each thing on the bench is drawn. Positions are in breadboard pitches;
// the board's top face is y = 0.
#pragma once

#include <algorithm>
#include <cmath>
#include <vector>

#include "bsim/board/board_model.hpp"
#include "gfx.hpp"
#include <rlgl.h>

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

// In the order of bsim::kWireColorNames.
inline Color wireColor(int index) {
  static const unsigned palette[] = {0xD9362E, 0x26282E, 0xE8862A, 0xEBCB3A, 0x34A853,
                                     0x4078E6, 0xA05AC8, 0xE8E8EC, 0x3CC3C8, 0xE86A8C};
  return rgb(palette[((index % 10) + 10) % 10]);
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
    // The bench, the mat and its print, and the board's shadow all lie flat under everything else. They
    // are painted back to front without the depth test: layers a hundredth of a unit apart would
    // otherwise fight over the same pixels and flicker as the view moves.
    rlDrawRenderBatchActive();
    rlDisableDepthTest();
    g.box({mid, -1.08f, 0}, {900.0f, 0.1f, 900.0f}, {46, 40, 36, 255}, 0.0f, 0.15f);       // workbench top
    // A cutting mat under the board, with its printed grid.
    const float matW = length + 34.0f, matD = 54.0f;
    g.box({mid, -1.02f, 0}, {matW, 0.06f, matD}, {30, 62, 60, 255}, 0.0f, 0.12f);
    for (int i = 0; i <= int(matW / 2.0f); ++i) {
      const float x = mid - matW / 2 + 2.0f * i;
      g.box({x, -0.985f, 0}, {i % 5 == 0 ? 0.09f : 0.05f, 0.012f, matD - 1.0f}, {168, 206, 196, (unsigned char)(i % 5 == 0 ? 105 : 42)}, 0.6f, 0.0f);
    }
    for (int i = 0; i <= int(matD / 2.0f); ++i) {
      const float z = -matD / 2 + 2.0f * i;
      g.box({mid, -0.985f, z}, {matW - 1.0f, 0.012f, i % 5 == 0 ? 0.09f : 0.05f}, {168, 206, 196, (unsigned char)(i % 5 == 0 ? 105 : 42)}, 0.6f, 0.0f);
    }
    g.box({mid + 0.5f, -0.97f, 0.6f}, {length + 1.6f, 0.02f, 22.8f}, {0, 0, 0, 120});      // soft shadow
    rlDrawRenderBatchActive();
    rlEnableDepthTest();
    g.box({mid, -0.55f, 0}, {length, 0.9f, 21.0f}, {214, 208, 190, 255}, 0.0f, 0.1f);      // sides
    g.box({mid, -0.06f, 0}, {length - 0.12f, 0.12f, 20.88f}, {240, 235, 219, 255}, 0.0f, 0.3f);  // top plate
    // Everything printed or moulded into the top face is painted over it without the depth test: these
    // layers are thousandths of a unit apart. The top plate's depth still hides what is under the board.
    rlDisableDepthTest();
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
    rlEnableDepthTest();  // the caller may print more on the board first (see scene::draw)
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

  // Buzzer: a black can with a hole in the top.
  void buzzer(Vector3 a, Vector3 b) {
    const Vector3 mid = Vector3Lerp(a, b, 0.5f);
    const float r = std::max(1.3f, Vector3Distance(a, b) * 0.5f + 0.3f);
    leg(a, 0.4f);
    leg(b, 0.4f);
    g.rod(lifted(mid, 0.3f), lifted(mid, 1.9f), r, {24, 24, 27, 255}, 0.0f, 0.5f);
    g.rod(lifted(mid, 1.9f), lifted(mid, 1.92f), 0.28f, {70, 70, 76, 255});  // sound hole
    g.ball(lifted(Vector3Lerp(mid, a, 0.6f), 1.92f), 0.1f, {236, 236, 236, 255});  // the + mark, by leg a
  }

  // DC motor: a metal can standing on its legs, with a shaft and a two-bladed propeller turned to `angle`.
  void motor(Vector3 a, Vector3 b, float angle) {
    const Vector3 mid = Vector3Lerp(a, b, 0.5f);
    const float r = std::max(1.2f, Vector3Distance(a, b) * 0.5f + 0.2f);
    leg(a, 0.4f);
    leg(b, 0.4f);
    g.rod(lifted(mid, 0.3f), lifted(mid, 2.3f), r, {168, 172, 182, 255}, 0.0f, kMetalGloss);
    g.rod(lifted(mid, 2.3f), lifted(mid, 2.5f), r * 0.55f, {40, 42, 48, 255}, 0.0f, 0.4f);
    g.rod(lifted(mid, 2.5f), lifted(mid, 3.3f), 0.12f, kMetal, 0.0f, kMetalGloss);
    const Vector3 hub = lifted(mid, 3.2f), blade = {std::cos(angle) * r * 1.25f, 0, std::sin(angle) * r * 1.25f};
    g.rod(Vector3Subtract(hub, blade), Vector3Add(hub, blade), 0.16f, {236, 96, 60, 255}, 0.0f, 0.4f);
    g.ball(hub, 0.24f, {250, 220, 90, 255}, 0.0f, 0.5f);
  }

  // Relay: a blue case the size of a chip.
  void relay(const std::vector<Vector3>& pins, bool energised) {
    const DipFrame f = dipFrame(pins);
    const float length = f.rowLength + 1.0f, width = f.rowGap + 0.4f;
    dipLegs(pins, f, width / 2 - 0.5f);
    dipBox(f, 0, 0, 0.8f, length, 1.7f, width, {36, 92, 170, 255}, 0.0f, 0.45f);
    const Vector3 lamp = dipPoint(f, -length / 2 + 0.6f, 0, 1.66f);
    g.ball(lamp, 0.2f, energised ? Color{255, 210, 80, 255} : Color{30, 50, 90, 255}, energised ? 1.0f : 0.0f, 0.5f);
  }

  // Piezo speaker: a brass disc with a ceramic disc on it.
  void speaker(Vector3 a, Vector3 b) {
    const Vector3 mid = Vector3Lerp(a, b, 0.5f);
    leg(a, 0.6f);
    leg(b, 0.6f);
    g.rod(lifted(mid, 0.55f), lifted(mid, 0.68f), std::max(1.5f, Vector3Distance(a, b) * 0.5f + 0.3f), {204, 166, 74, 255}, 0.0f, 0.8f);
    g.rod(lifted(mid, 0.68f), lifted(mid, 0.73f), 0.95f, {226, 226, 220, 255}, 0.0f, 0.3f);
  }

  // Sound coming off a part: flat rings that spread and fade. `phase` runs 0..1.
  void soundRings(Vector3 a, Vector3 b, float loudness, float phase) {
    const Vector3 mid = Vector3Lerp(a, b, 0.5f);
    for (int i = 0; i < 3; ++i) {
      const float t = std::fmod(phase + i / 3.0f, 1.0f);
      const Vector3 at = lifted(mid, 2.2f + 2.0f * t);
      g.rod(at, lifted(at, at.y + 0.03f), 1.0f + 2.2f * t, {255, 255, 255, (unsigned char)(110.0f * (1.0f - t) * std::min(1.0f, 0.4f + loudness))}, 1.0f, 0.0f);
    }
  }

  // Photoresistor: a small disc facing up, with its wiggly track. Paler when more light falls on it.
  void lightSensor(Vector3 a, Vector3 b, float light) {
    const Vector3 mid = Vector3Lerp(a, b, 0.5f);
    for (const Vector3& hole : {a, b}) {
      leg(hole, 0.4f);
      g.rod(lifted(hole, 0.4f), lifted(Vector3Lerp(hole, mid, 0.6f), 0.95f), kLeg, kMetal, 0.0f, kMetalGloss);
    }
    g.rod(lifted(mid, 0.9f), lifted(mid, 1.1f), 0.8f, rgb(0xD8C690, 0.55f + 0.45f * light), 0.25f * light, 0.3f);
    for (float offset : {-0.36f, 0.0f, 0.36f})
      g.boxAlong(Vector3Add(a, {0, 0, offset}), Vector3Add(b, {0, 0, offset}), 1.11f, {1.0f, 0.03f, 0.1f}, {176, 54, 40, 255});
  }

  // Water probe: a small board standing on its two legs, with bare interleaved tracks. Drops gather on it as it gets wet.
  void waterSensor(Vector3 a, Vector3 b, float wet) {
    const Vector3 mid = Vector3Lerp(a, b, 0.5f);
    leg(a, 0.5f);
    leg(b, 0.5f);
    const float len = Vector3Distance(a, b) + 0.9f;
    g.boxAlong(a, b, 0.55f, {len, 0.12f, 2.2f}, {150, 44, 40, 255}, 0.3f);
    for (int i = 0; i < 6; ++i) {
      const float z = -0.8f + 0.32f * float(i);
      const Vector3 shift = {0, 0, z};
      const Vector3 from = Vector3Lerp(a, b, i % 2 ? 0.12f : -0.05f), to = Vector3Lerp(a, b, i % 2 ? 1.05f : 0.88f);
      g.boxAlong(Vector3Add(from, shift), Vector3Add(to, shift), 0.63f, {Vector3Distance(from, to), 0.03f, 0.13f}, {214, 190, 120, 255}, kMetalGloss);
    }
    const int drops = int(std::lround(wet * 7.0f));
    for (int i = 0; i < drops; ++i) {
      const float along = 0.12f + 0.76f * std::fmod(0.37f * float(i) + 0.1f, 1.0f);
      const float z = -0.75f + 1.5f * std::fmod(0.61f * float(i) + 0.3f, 1.0f);
      g.ball(Vector3Add(lifted(Vector3Lerp(a, b, along), 0.68f), {0, 0, z}), 0.17f + 0.1f * wet, {86, 160, 236, 255}, 0.15f, 0.9f);
    }
    (void)mid;
  }

  // Thermistor: a bead on two legs, bluer when cold and redder when hot.
  void thermistor(Vector3 a, Vector3 b, float heat) {
    const Vector3 mid = Vector3Lerp(a, b, 0.5f);
    for (const Vector3& hole : {a, b}) {
      leg(hole, 0.4f);
      g.rod(lifted(hole, 0.4f), lifted(Vector3Lerp(hole, mid, 0.7f), 1.0f), kLeg, kMetal, 0.0f, kMetalGloss);
    }
    g.ball(lifted(mid, 1.15f), 0.5f, ColorLerp({52, 92, 170, 255}, {214, 70, 48, 255}, heat), 0.0f, 0.5f);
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

  // The same body with a blue cap: a button that springs back when let go.
  void pushButton(Vector3 a, Vector3 b, bool held) {
    const Vector3 mid = Vector3Lerp(a, b, 0.5f);
    leg(a, 0.3f);
    leg(b, 0.3f);
    const float len = Vector3Distance(a, b) + 0.7f;
    g.boxAlong(a, b, 0.48f, {len, 0.8f, 2.3f}, {32, 33, 38, 255}, 0.35f);
    g.boxAlong(a, b, 0.9f, {len - 0.15f, 0.06f, 2.15f}, {176, 178, 186, 255}, kMetalGloss);
    g.rod(lifted(mid, 0.9f), lifted(mid, held ? 1.05f : 1.5f), 0.7f, held ? Color{120, 190, 255, 255} : Color{52, 112, 214, 255}, 0.0f, 0.5f);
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

  // ---- chips and displays: two rows of pins either side of the gap ----

  // Where a DIP package sits, worked out from its pin holes (pin 1 first).
  struct DipFrame {
    Vector3 centre;  // on the board, midway between the two rows
    Vector3 along;   // unit vector from pin 1 down its row
    Vector3 up;      // unit vector from the pin-1 row to the opposite row
    float rowLength; // first to last pin of a row
    float rowGap;    // between the two rows
  };
  static DipFrame dipFrame(const std::vector<Vector3>& pins) {
    const size_t n = pins.size();
    const Vector3 first = pins[0], endOfRow = pins[n / 2 - 1], last = pins[n - 1];
    DipFrame f;
    f.rowLength = Vector3Distance(first, endOfRow);
    f.rowGap = Vector3Distance(first, last);
    f.along = f.rowLength > 1e-4f ? Vector3Normalize(Vector3Subtract(endOfRow, first)) : Vector3{1, 0, 0};
    f.up = Vector3Normalize(Vector3Subtract(last, first));
    f.centre = Vector3Lerp(Vector3Lerp(first, endOfRow, 0.5f), Vector3Lerp(last, pins[n / 2], 0.5f), 0.5f);
    return f;
  }
  // A point on the package: u along the rows, v toward the far row, at height y.
  static Vector3 dipPoint(const DipFrame& f, float u, float v, float y) {
    return lifted(Vector3Add(f.centre, Vector3Add(Vector3Scale(f.along, u), Vector3Scale(f.up, v))), y);
  }
  // A box on the package, `length` along the rows and `width` across them.
  void dipBox(const DipFrame& f, float u, float v, float y, float length, float height, float width, Color c,
              float emissive = 0.0f, float gloss = 0.25f) {
    const Vector3 at = dipPoint(f, u, v, y);
    g.draw(g.cube, gfx::Renderer::place({length, height, width}, gfx::Renderer::heading({0, 0, 0}, f.along), at), c, emissive, gloss);
  }

  // Legs: down into each hole, and in under the body.
  void dipLegs(const std::vector<Vector3>& pins, const DipFrame& f, float bodyHalfWidth) {
    for (size_t i = 0; i < pins.size(); ++i) {
      const float side = i < pins.size() / 2 ? -1.0f : 1.0f;  // which row
      const Vector3 shoulder = lifted(Vector3Add(pins[i], Vector3Scale(f.up, -side * (f.rowGap / 2 - bodyHalfWidth))), 0.55f);
      g.rod(lifted(pins[i], -0.35f), lifted(pins[i], 0.55f), kLeg * 1.3f, kMetal, 0.0f, kMetalGloss);
      g.rod(lifted(pins[i], 0.55f), shoulder, kLeg * 1.3f, kMetal, 0.0f, kMetalGloss);
    }
  }

  // A black chip: body between the pin rows, a notch and a dot at the pin-1 end.
  void chip(const std::vector<Vector3>& pins) {
    const DipFrame f = dipFrame(pins);
    const float length = f.rowLength + 1.0f, width = f.rowGap - 0.7f;
    dipLegs(pins, f, width / 2);
    const float top = 0.8f + 0.45f;
    dipBox(f, 0, 0, 0.8f, length, 0.9f, width, {26, 26, 29, 255}, 0.0f, 0.45f);
    // The notch: a half-round dip in the middle of the pin-1 end, drawn as a darker half-disc on the top face.
    const Vector3 notch = dipPoint(f, -length / 2, 0, top - 0.01f);
    // The mesh's flat side is 0.55 of the radius from its centre: put the centre that far in. dPrism turns the flat side away from `facing`, so it lies along the end.
    g.dPrism(Vector3Add(notch, Vector3Scale(f.along, 0.55f * 0.4f)), 0.4f, 0.05f, f.along, {8, 8, 10, 255}, 0.1f);
    // The pin-1 dot: a small round dimple in the corner above pin 1.
    const Vector3 dot = dipPoint(f, -length / 2 + 0.55f, -width / 2 + 0.35f, top - 0.01f);
    g.rod(dot, lifted(dot, top + 0.04f), 0.15f, {72, 72, 78, 255}, 0.0f, 0.7f);
  }

  // Seven-segment display. `lit` is the brightness of segments a b c d e f g and the decimal point.
  void sevenSegment(const std::vector<Vector3>& pins, const std::vector<float>& lit, unsigned color) {
    const DipFrame f = dipFrame(pins);
    const float length = f.rowLength + 1.2f, width = f.rowGap + 1.5f, top = 2.3f;
    for (const Vector3& pin : pins) leg(pin, 0.6f);
    dipBox(f, 0, 0, 0.2f + top / 2, length, top, width, {226, 226, 222, 255}, 0.0f, 0.3f);      // white case
    dipBox(f, 0, 0, 0.2f + top + 0.01f, length - 0.3f, 0.04f, width - 0.3f, {22, 22, 25, 255});  // dark face

    const float y = 0.2f + top + 0.05f, h = 2.35f, w = 1.25f;
    auto segment = [&](int index, float u, float v, bool horizontal) {
      const float level = index < int(lit.size()) ? lit[index] : 0.0f;
      const Color c = level > 0.02f ? rgb(color, 0.5f + 0.5f * level) : Color{58, 24, 22, 255};
      dipBox(f, u, v, y, horizontal ? 2.0f : 0.42f, 0.04f, horizontal ? 0.42f : 2.0f, c, level, 0.0f);
    };
    segment(0, 0, h, true);             // a: top
    segment(1, w, h / 2, false);        // b: upper right
    segment(2, w, -h / 2, false);       // c: lower right
    segment(3, 0, -h, true);            // d: bottom
    segment(4, -w, -h / 2, false);      // e: lower left
    segment(5, -w, h / 2, false);       // f: upper left
    segment(6, 0, 0, true);             // g: middle
    const float point = lit.size() > 7 ? lit[7] : 0.0f;
    dipBox(f, w + 0.85f, -h, y, 0.42f, 0.04f, 0.42f, point > 0.02f ? rgb(color) : Color{58, 24, 22, 255}, point, 0.0f);
  }

  // Ten-LED bar graph. `lit` is the brightness of each bar, pin 1's first.
  void barGraph(const std::vector<Vector3>& pins, const std::vector<float>& lit, unsigned color) {
    const DipFrame f = dipFrame(pins);
    const float length = f.rowLength + 1.0f, width = f.rowGap - 0.5f;
    dipLegs(pins, f, width / 2);
    dipBox(f, 0, 0, 0.95f, length, 1.2f, width, {30, 30, 33, 255}, 0.0f, 0.4f);
    for (int i = 0; i < 10; ++i) {
      const float level = i < int(lit.size()) ? lit[i] : 0.0f;
      const Color c = level > 0.02f ? rgb(color, 0.5f + 0.5f * level) : Color{70, 26, 24, 255};
      dipBox(f, -f.rowLength / 2 + float(i), 0, 1.57f, 0.62f, 0.04f, width - 0.5f, c, level, 0.0f);
    }
  }

  // RGB LED: four legs in a row under one clear lens. The solid parts only; see ledLens.
  void rgbLedBase(const std::vector<Vector3>& pins) {
    const Vector3 mid = Vector3Lerp(pins.front(), pins.back(), 0.5f);
    for (const Vector3& pin : pins) {
      leg(pin, 0.4f);
      g.rod(lifted(pin, 0.4f), lifted(Vector3Lerp(pin, mid, 0.75f), 0.8f), kLeg, kMetal, 0.0f, kMetalGloss);
    }
    g.rod(lifted(mid, 0.7f), lifted(mid, 0.86f), 0.84f, {214, 216, 222, 255}, 0.0f, 0.5f);  // flange
  }

  // ---- modules: boards and cases standing on a row of legs ----
  // Their sizes are repeated in core/src/board/footprint.cpp, which keeps bodies from overlapping.

  // Where a module sits, from its first and last leg.
  struct RowFrame {
    Vector3 mid;    // on the board, the middle of the row of legs
    Vector3 along;  // unit vector from the first leg to the last
    Vector3 front;  // unit vector the module faces: toward the viewer when the legs run left to right
  };
  static RowFrame rowFrame(Vector3 a, Vector3 b) {
    RowFrame f;
    f.mid = Vector3Lerp(a, b, 0.5f);
    f.along = Vector3Distance(a, b) > 1e-4f ? Vector3Normalize(Vector3Subtract(b, a)) : Vector3{1, 0, 0};
    f.front = {-f.along.z, 0.0f, f.along.x};
    return f;
  }
  // A point on the module: u along the legs, v out of its face, at height y.
  static Vector3 rowPoint(const RowFrame& f, float u, float v, float y) {
    return lifted(Vector3Add(f.mid, Vector3Add(Vector3Scale(f.along, u), Vector3Scale(f.front, v))), y);
  }
  // A box centred there: `length` along the legs, `depth` front to back.
  void rowBox(const RowFrame& f, float u, float v, float y, float length, float height, float depth, Color c, float emissive = 0.0f,
              float gloss = 0.25f) {
    g.draw(g.cube, gfx::Renderer::place({length, height, depth}, gfx::Renderer::heading({0, 0, 0}, f.along), rowPoint(f, u, v, y)), c,
           emissive, gloss);
  }

  // Hobby servo: a blue case on three legs with its horn turned to `degrees` (0 along the legs, 90 forward).
  void servo(const std::vector<Vector3>& pins, float degrees) {
    const RowFrame f = rowFrame(pins.front(), pins.back());
    for (const Vector3& pin : pins) leg(pin, 0.5f);
    const Color blue = {38, 96, 190, 255}, dark = {30, 76, 156, 255}, white = {238, 238, 232, 255};
    rowBox(f, 0, 0, 2.1f, 4.6f, 3.4f, 2.4f, blue, 0.0f, 0.4f);
    rowBox(f, 0, 0, 2.95f, 6.0f, 0.22f, 2.4f, dark, 0.0f, 0.4f);  // mounting ears
    rowBox(f, 0, 1.205f, 2.0f, 2.8f, 1.5f, 0.02f, {226, 228, 232, 255});  // label
    const float shaft = 0.9f;
    g.rod(rowPoint(f, shaft, 0, 3.8f), rowPoint(f, shaft, 0, 4.12f), 1.1f, blue, 0.0f, 0.4f);
    g.rod(rowPoint(f, -0.5f, 0, 3.8f), rowPoint(f, -0.5f, 0, 3.98f), 0.6f, blue, 0.0f, 0.4f);
    g.rod(rowPoint(f, shaft, 0, 4.12f), rowPoint(f, shaft, 0, 4.42f), 0.3f, white, 0.0f, 0.4f);
    const float angle = degrees * DEG2RAD;
    const Vector3 hub = rowPoint(f, shaft, 0, 4.36f);
    const Vector3 dir = Vector3Add(Vector3Scale(f.along, std::cos(angle)), Vector3Scale(f.front, std::sin(angle)));
    const Vector3 tip = Vector3Add(hub, Vector3Scale(dir, 2.0f));
    g.boxAlong(hub, tip, 4.36f, {2.0f, 0.14f, 0.5f}, white, 0.4f);
    g.rod(lifted(hub, 4.28f), lifted(hub, 4.5f), 0.46f, white, 0.0f, 0.4f);
    g.rod(lifted(tip, 4.29f), lifted(tip, 4.43f), 0.25f, white, 0.0f, 0.4f);
    g.rod(lifted(hub, 4.5f), lifted(hub, 4.54f), 0.14f, {60, 60, 66, 255}, 0.0f, kMetalGloss);  // screw
  }

  // Ultrasonic sensor: a board on edge with two round transducers looking forward.
  void ultrasonic(const std::vector<Vector3>& pins) {
    const RowFrame f = rowFrame(pins.front(), pins.back());
    for (const Vector3& pin : pins) leg(pin, 0.9f);
    rowBox(f, 0, 0, 0.62f, float(pins.size()) + 0.2f, 0.4f, 0.4f, {24, 24, 27, 255});  // the header the legs come out of
    rowBox(f, 0, 0, 2.5f, 7.6f, 3.4f, 0.16f, {28, 84, 150, 255}, 0.0f, 0.35f);
    for (float u : {-2.1f, 2.1f}) {
      g.rod(rowPoint(f, u, 0.08f, 2.55f), rowPoint(f, u, 1.2f, 2.55f), 1.3f, {198, 200, 206, 255}, 0.0f, kMetalGloss);
      g.rod(rowPoint(f, u, 1.2f, 2.55f), rowPoint(f, u, 1.215f, 2.55f), 1.08f, {36, 36, 40, 255});
    }
    rowBox(f, 0, 0.2f, 3.75f, 1.1f, 0.4f, 0.3f, {190, 192, 198, 255}, 0.0f, kMetalGloss);  // crystal
  }

  // Character display 16 x 2: a board on edge, legs along its bottom, the screen on its face.
  // The characters themselves are printed on the screen afterwards (see printChipMarkings in scene.cpp).
  static constexpr float kLcdCellWidth = 0.95f, kLcdLineHeight = 1.8f, kLcdCharHeight = 1.5f, kLcdScreenY = 4.6f, kLcdFace = 0.83f;
  static Vector3 lcdCell(const RowFrame& f, int column, int row, float dy = 0.0f) {
    return rowPoint(f, (float(column) - 7.5f) * kLcdCellWidth, kLcdFace, kLcdScreenY + (0.5f - float(row)) * kLcdLineHeight + dy);
  }
  void lcd(const std::vector<Vector3>& pins, bool lit) {
    const RowFrame f = rowFrame(pins.front(), pins.back());
    for (const Vector3& pin : pins) leg(pin, 0.7f);
    rowBox(f, 0, 0, 4.2f, 18.0f, 7.2f, 0.16f, {22, 104, 62, 255}, 0.0f, 0.35f);
    rowBox(f, 0, 0.45f, kLcdScreenY, 16.6f, 5.0f, 0.7f, {24, 24, 27, 255}, 0.0f, 0.4f);  // frame
    rowBox(f, 0, 0.805f, kLcdScreenY, 15.6f, 3.9f, 0.02f, lit ? Color{164, 208, 52, 255} : Color{92, 108, 62, 255}, lit ? 0.8f : 0.0f, 0.5f);
    for (float u : {-8.3f, 8.3f})
      for (float y : {1.3f, 7.1f}) g.rod(rowPoint(f, u, -0.09f, y), rowPoint(f, u, 0.09f, y), 0.3f, {200, 202, 208, 255}, 0.0f, kMetalGloss);
  }

  // PIR motion sensor: a white dome on a small board. It glows a little while it sees motion.
  void motionSensor(const std::vector<Vector3>& pins, bool motion) {
    const RowFrame f = rowFrame(pins.front(), pins.back());
    for (const Vector3& pin : pins) leg(pin, 0.85f);
    rowBox(f, 0, 0, 0.9f, 3.3f, 0.14f, 3.3f, {26, 110, 66, 255}, 0.0f, 0.35f);
    const Color dome = motion ? Color{255, 176, 150, 255} : Color{236, 236, 230, 255};
    g.rod(lifted(f.mid, 0.97f), lifted(f.mid, 1.2f), 1.6f, {226, 226, 220, 255}, 0.0f, 0.3f);
    g.halfBall(lifted(f.mid, 1.2f), 1.5f, dome, motion ? 0.45f : 0.0f, 0.6f);
  }

  // Slide switch: a metal case on three legs; the knob sits toward the leg the middle one is joined to.
  void slideSwitch(const std::vector<Vector3>& pins, bool towardLast) {
    const RowFrame f = rowFrame(pins.front(), pins.back());
    for (const Vector3& pin : pins) leg(pin, 0.4f);
    rowBox(f, 0, 0, 0.8f, 3.3f, 0.9f, 1.1f, {172, 174, 182, 255}, 0.0f, kMetalGloss);
    rowBox(f, 0, 0, 1.26f, 2.1f, 0.03f, 0.5f, {34, 34, 38, 255});  // the slot
    rowBox(f, towardLast ? 0.6f : -0.6f, 0, 1.5f, 0.75f, 0.56f, 0.6f, {28, 28, 32, 255}, 0.0f, 0.4f);
  }

  // Tilt switch: a small can on two legs. Tipped over, the ball inside joins the contacts.
  void tiltSwitch(Vector3 a, Vector3 b, bool tipped) {
    const Vector3 mid = Vector3Lerp(a, b, 0.5f);
    for (const Vector3& hole : {a, b}) {
      leg(hole, 0.3f);
      g.rod(lifted(hole, 0.3f), lifted(Vector3Lerp(hole, mid, 0.85f), 0.55f), kLeg, kMetal, 0.0f, kMetalGloss);
    }
    const Vector3 across = Vector3Normalize(Vector3{-(b.z - a.z), 0.0f, b.x - a.x});
    const Vector3 top = tipped ? Vector3Add(lifted(mid, 2.0f), Vector3Scale(across, 0.95f)) : lifted(mid, 2.4f);
    g.rod(lifted(mid, 0.5f), top, 0.5f, {188, 160, 84, 255}, 0.0f, kMetalGloss);
    g.ball(top, 0.5f, {188, 160, 84, 255}, 0.0f, kMetalGloss);
    g.rod(lifted(mid, 0.45f), lifted(mid, 0.6f), 0.54f, {40, 40, 44, 255});
  }

  // Joystick module: a board with a black housing and a stick, pushed along the legs by `x` (0..1).
  void joystick(const std::vector<Vector3>& pins, float x, bool pressed) {
    const RowFrame f = rowFrame(pins.front(), pins.back());
    for (const Vector3& pin : pins) leg(pin, 0.8f);
    rowBox(f, 0, 0, 0.8f, 5.2f, 0.14f, 4.4f, {150, 34, 40, 255}, 0.0f, 0.35f);
    rowBox(f, 0, 0, 1.6f, 3.2f, 1.5f, 3.2f, {30, 30, 34, 255}, 0.0f, 0.4f);
    const float lean = (x - 0.5f) * 2.0f * 25.0f * DEG2RAD, reach = pressed ? 1.0f : 1.3f;
    const Vector3 base = rowPoint(f, 0, 0, 2.3f);
    const Vector3 top = Vector3Add(base, Vector3Add(Vector3Scale(f.along, std::sin(lean) * reach), Vector3{0, std::cos(lean) * reach, 0}));
    g.rod(base, top, 0.3f, {48, 48, 54, 255}, 0.0f, 0.4f);
    g.rod(top, Vector3Add(top, {0, 0.3f, 0}), 1.0f, {36, 36, 40, 255}, 0.0f, 0.3f);
    g.halfBall(Vector3Add(top, {0, 0.3f, 0}), 1.0f, {36, 36, 40, 255}, 0.0f, 0.3f);
  }

  // Arduino Nano: a blue board on two rows of pins, with its processor, USB socket, reset button and two lamps.
  void nano(const std::vector<Vector3>& pins, bool powered, bool pin13) {
    const DipFrame f = dipFrame(pins);
    for (const Vector3& pin : pins) leg(pin, 0.75f);
    for (float side : {-0.5f, 0.5f}) dipBox(f, 0, side * f.rowGap, 0.5f, f.rowLength + 1.0f, 0.5f, 0.8f, {24, 24, 27, 255});
    const float length = f.rowLength + 2.4f;
    dipBox(f, 0, 0, 0.82f, length, 0.14f, f.rowGap + 0.9f, {22, 72, 146, 255}, 0.0f, 0.4f);
    for (const Vector3& pin : pins) g.rod(lifted(pin, 0.89f), lifted(pin, 0.905f), 0.2f, {214, 190, 120, 255}, 0.0f, kMetalGloss);  // solder pads
    g.draw(g.cube, gfx::Renderer::place({2.6f, 0.3f, 2.6f}, MatrixMultiply(MatrixRotateY(PI / 4.0f), gfx::Renderer::heading({0, 0, 0}, f.along)),
                                        dipPoint(f, -0.8f, 0, 1.04f)), {28, 28, 31, 255}, 0.0f, 0.45f);  // the processor, set cornerwise
    dipBox(f, length / 2 - 1.2f, 0, 1.33f, 2.4f, 0.9f, 3.0f, {196, 198, 206, 255}, 0.0f, kMetalGloss);   // USB socket, at the D12/D13 end
    dipBox(f, -length / 2 + 0.9f, 0, 1.2f, 0.9f, 0.65f, 1.9f, {24, 24, 27, 255});                         // programming header
    dipBox(f, 2.4f, 0, 1.02f, 1.1f, 0.28f, 1.1f, {196, 198, 206, 255}, 0.0f, kMetalGloss);                 // reset button
    g.rod(dipPoint(f, 2.4f, 0, 1.16f), dipPoint(f, 2.4f, 0, 1.3f), 0.28f, {230, 230, 226, 255});
    dipBox(f, 4.0f, -0.9f, 0.95f, 0.5f, 0.14f, 0.32f, powered ? Color{90, 255, 120, 255} : Color{40, 84, 50, 255}, powered ? 1.0f : 0.0f);
    dipBox(f, 4.0f, 0.9f, 0.95f, 0.5f, 0.14f, 0.32f, pin13 ? Color{255, 190, 70, 255} : Color{96, 72, 34, 255}, pin13 ? 1.0f : 0.0f);
  }

  // A scope probe: a coloured pin standing in its hole.
  void probe(const HoleRef& h, Color c) {
    g.rod(lifted(pos(h), 0.0f), lifted(pos(h), 2.6f), 0.09f, {200, 204, 212, 255}, 0.0f, kMetalGloss);
    g.rod(lifted(pos(h), 1.3f), lifted(pos(h), 3.4f), 0.3f, c, 0.35f, 0.4f);
  }
  void marker(const HoleRef& h, Color c) { g.box(lifted(pos(h), 0.03f), {0.74f, 0.03f, 0.74f}, c, 1.0f, 0.0f); }
};

}  // namespace shapes
