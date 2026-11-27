#include "flow.hpp"

#include <algorithm>
#include <cmath>

#include <raymath.h>
#include <rlgl.h>

#include "shapes.hpp"

using namespace bsim;
using shapes::lifted;
using shapes::pos;
using shapes::wirePath;

namespace {
constexpr double kVisible = 1e-9;     // amps; below this nothing moves
constexpr double kFullyShown = 1e-6;  // amps; from here up the dots are fully opaque
constexpr double kSpeedPerDecade = 1.4;  // pitches a second for each decade above a microamp
constexpr float kMaxStepShare = 0.43f;   // of the spacing, per frame: more than half would look like moving backwards
constexpr float kDotSize = 0.6f;         // pitches across, rim included: the bright core is a little wider than a jumper wire
const Color kConventional = {255, 214, 0, 255}, kElectron = {64, 224, 255, 255};

// A white disc with a soft dark rim, so the dots read on the white board and on dark wires alike.
// White in the middle so the tint sets the colour; the rim stays dark whatever the tint.
Texture2D makeSprite() {
  constexpr int kSize = 64;
  Image image = GenImageColor(kSize, kSize, BLANK);
  for (int y = 0; y < kSize; ++y)
    for (int x = 0; x < kSize; ++x) {
      const float dx = (x + 0.5f) / kSize * 2 - 1, dy = (y + 0.5f) / kSize * 2 - 1, r = std::sqrt(dx * dx + dy * dy);
      const float inside = std::clamp((0.62f - r) / 0.06f, 0.0f, 1.0f);  // the bright core, anti-aliased
      const float rim = std::clamp((0.92f - r) / 0.08f, 0.0f, 1.0f);     // the dark edge around it
      const unsigned char shade = (unsigned char)(255.0f * inside + 40.0f * (1.0f - inside));
      ImageDrawPixel(&image, x, y, {shade, shade, shade, (unsigned char)(255.0f * std::max(inside, 0.75f * rim))});
    }
  Texture2D t = LoadTextureFromImage(image);
  UnloadImage(image);
  GenTextureMipmaps(&t);
  SetTextureFilter(t, TEXTURE_FILTER_TRILINEAR);
  return t;
}
}  // namespace

FlowBeads::~FlowBeads() {
  if (sprite_.id != 0 && IsWindowReady()) UnloadTexture(sprite_);
}

void FlowBeads::dot(Vector3 at, float alpha) {
  // Brought forward to the surface of the wire, so the wire does not hide half of it.
  const Vector3 toCamera = Vector3Normalize(Vector3Subtract(camera_->position, at));
  const Color base = electrons ? kElectron : kConventional;
  DrawBillboard(*camera_, sprite_, Vector3Add(at, Vector3Scale(toCamera, 0.2f)), kDotSize,
                {base.r, base.g, base.b, (unsigned char)(255.0f * alpha)});
}

void FlowBeads::along(const std::vector<Vector3>& path, double amps, int key, float seconds, float spacing) {
  const double magnitude = std::fabs(amps);
  if (magnitude < kVisible) return;
  const float alpha = float(std::clamp(std::log10(magnitude / kVisible) / std::log10(kFullyShown / kVisible), 0.15, 1.0));
  // Speed on a log scale, capped so that no dot ever moves more than about half the spacing in a frame.
  const float speed = float(kSpeedPerDecade * std::log10(1.0 + magnitude / kFullyShown));
  const float step = std::min(speed * seconds, kMaxStepShare * spacing);
  const bool forward = (amps > 0) != electrons;  // electrons run against conventional current
  float& phase = phase_[key];
  phase = std::fmod(phase + (forward ? step : -step), spacing);
  if (phase < 0) phase += spacing;

  float travelled = 0.0f, next = phase;
  for (size_t i = 1; i < path.size(); ++i) {
    const float segment = Vector3Distance(path[i - 1], path[i]);
    if (segment < 1e-5f) continue;
    while (next <= travelled + segment) {
      dot(Vector3Lerp(path[i - 1], path[i], (next - travelled) / segment), alpha);
      next += spacing;
    }
    travelled += segment;
  }
}

void FlowBeads::draw(const BoardModel& model, const Camera3D& camera, float seconds) {
  if (sprite_.id == 0) sprite_ = makeSprite();
  camera_ = &camera;
  // In front of what they ride on, hidden by what stands before them, but writing no depth of their
  // own: one dot's see-through corner must not cut into the next.
  rlDrawRenderBatchActive();
  rlDisableDepthMask();

  // Battery leads: out of the plus terminal, back into the minus.
  along(wirePath(shapes::kBatteryPlus, pos(model.batteryPlus())), model.batteryCurrent(), -1, seconds);
  along(wirePath(pos(model.batteryMinus()), shapes::kBatteryMinus), model.batteryCurrent(), -2, seconds);

  for (const Part& p : model.parts()) {
    if (p.kind == PartKind::Chip || p.kind == PartKind::RgbLed) continue;  // too many legs to tell a story with dots
    const Vector3 a = pos(p.a), b = pos(p.b);
    const auto legs = model.legCurrents(p.id);
    if (p.kind == PartKind::Wire) {
      along(wirePath(a, b), legs[0], p.id * 4, seconds);
    } else if (p.pins.size() == 3) {
      // One short run per leg, into or out of the body.
      const Vector3 holes[3] = {a, pos(p.mid), b};
      for (int i = 0; i < 3; ++i) along({lifted(holes[i], -0.1f), lifted(holes[i], 1.0f)}, legs[i], p.id * 4 + i, seconds, 0.55f);
    } else if (p.pins.size() == 2) {
      const bool upright = p.kind == PartKind::Capacitor && shapes::radialCapacitor(a, b);
      const float h = upright ? 0.4f : shapes::bodyHeight(p.kind);
      along({a, lifted(a, h), lifted(b, h), b}, legs[0], p.id * 4, seconds);
    }
  }
  rlDrawRenderBatchActive();
  rlEnableDepthMask();
}
