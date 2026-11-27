#include "picking.hpp"

#include <cmath>

#include <raymath.h>

#include "shapes.hpp"

using namespace bsim;
using shapes::lifted;
using shapes::pos;

namespace pick {

namespace {
constexpr int kSamples = 8;           // points taken along a part's length
constexpr float kGrabRadius = 0.75f;  // how close the ray must pass to a point, in pitches

// A module: three or more legs in one row, a hole apart, that is not a transistor or a potentiometer.
bool standsInRow(const Part& p) {
  const size_t n = p.pins.size();
  return n >= 3 && !threeLegged(p.kind) && p.kind != PartKind::RgbLed &&
         std::fabs(BoardModel::span(p.pins.front(), p.pins.back()) - double(n - 1)) < 1e-3;
}

// How far a module's body reaches along its row from the middle, and how tall it is. Told apart by
// the number of legs, since that is all a Part says: 16 a character display, 5 a joystick, 4 an
// ultrasonic sensor; with 3, a chip is a servo or a regulator and anything else is low.
struct Extent {
  float halfLength, top;
};
Extent moduleExtent(const Part& p) {
  switch (p.pins.size()) {
    case 16: return {9.0f, 7.8f};
    case 5: return {2.6f, 4.3f};
    case 4: return {3.8f, 4.2f};
    default: return p.kind == PartKind::Chip ? Extent{2.3f, 4.4f} : Extent{1.6f, 2.5f};
  }
}
}  // namespace

std::optional<Vector2> planeAt(const Camera3D& camera, Vector2 screen) {
  const Ray ray = GetScreenToWorldRay(screen, camera);
  if (ray.direction.y > -1e-4f) return std::nullopt;  // looking at or above the horizon
  const float t = -ray.position.y / ray.direction.y;
  return Vector2{ray.position.x + t * ray.direction.x, ray.position.z + t * ray.direction.z};
}

std::optional<HoleRef> holeAt(const BoardModel& model, const Camera3D& camera, Vector2 screen) {
  const auto p = planeAt(camera, screen);
  return p ? model.holeNear(p->x, p->y) : std::nullopt;
}

std::vector<Vector3> outline(const Part& p) {
  const Vector3 a = pos(p.a), b = pos(p.b);
  std::vector<Vector3> pts;
  if (p.kind == PartKind::Wire) {
    for (int i = 0; i <= kSamples; ++i) pts.push_back(shapes::wirePoint(a, b, float(i) / kSamples));
    return pts;
  }
  if (standsInRow(p)) {
    // Along the legs first (so that the index still says how far along), then up and down the body.
    for (int i = 0; i <= kSamples; ++i) pts.push_back(lifted(Vector3Lerp(a, b, float(i) / kSamples), 0.9f));
    const Extent extent = moduleExtent(p);
    const Vector3 mid = Vector3Lerp(a, b, 0.5f), along = Vector3Normalize(Vector3Subtract(b, a));
    for (float y = 2.0f; y < extent.top; y += 1.2f)
      for (float u = -extent.halfLength + 0.6f; u <= extent.halfLength - 0.55f; u += 1.2f)
        pts.push_back(lifted(Vector3Add(mid, Vector3Scale(along, u)), y));
    return pts;
  }
  if (p.kind == PartKind::Chip) {
    // Along the body, between each facing pair of pins.
    const size_t n = p.pins.size();
    for (size_t i = 0; i < n / 2; ++i) pts.push_back(lifted(Vector3Lerp(pos(p.pins[i]), pos(p.pins[n - 1 - i]), 0.5f), 1.4f));
    return pts;
  }
  for (int i = 0; i <= kSamples; ++i) pts.push_back(lifted(Vector3Lerp(a, b, float(i) / kSamples), 0.9f));
  // Tall parts are also hit near their top.
  const bool tall = p.kind == PartKind::Led || p.kind == PartKind::RgbLed || p.kind == PartKind::Sounder || p.kind == PartKind::Motor || threeLegged(p.kind) ||
                    (p.kind == PartKind::Capacitor && shapes::radialCapacitor(a, b));
  if (tall) pts.push_back(lifted(Vector3Lerp(a, b, 0.5f), 1.7f));
  if (threeLegged(p.kind)) pts.push_back(lifted(Vector3Lerp(a, b, 0.5f), 2.6f));
  return pts;
}

Vector3 crown(const Part& p) {
  const Vector3 a = pos(p.a), b = pos(p.b);
  if (p.kind == PartKind::Wire) return shapes::wirePoint(a, b, 0.5f);
  if (standsInRow(p)) return lifted(Vector3Lerp(a, b, 0.5f), moduleExtent(p).top + 0.8f);
  if (p.kind == PartKind::Chip) {
    const Vector3 centre = Vector3Lerp(Vector3Lerp(a, b, 0.5f), Vector3Lerp(pos(p.pins[p.pins.size() / 2 - 1]), pos(p.pins[p.pins.size() / 2]), 0.5f), 0.5f);
    return lifted(centre, 2.6f);
  }
  if (p.kind == PartKind::RgbLed) return lifted(Vector3Lerp(a, b, 0.5f), 2.5f);
  const float h = threeLegged(p.kind) ? 2.6f : p.kind == PartKind::Led ? 2.5f : 1.6f;
  return lifted(Vector3Lerp(a, b, 0.5f), h);
}

Hit hitAt(const BoardModel& model, const Camera3D& camera, Vector2 screen) {
  const Ray ray = GetScreenToWorldRay(screen, camera);
  Hit best;
  float bestAlong = 1e9f;
  for (const Part& p : model.parts()) {
    const std::vector<Vector3> points = outline(p);
    for (size_t i = 0; i < points.size(); ++i) {
      const Vector3 v = Vector3Subtract(points[i], ray.position);
      const float along = Vector3DotProduct(v, ray.direction);
      const float off = Vector3Length(Vector3Subtract(v, Vector3Scale(ray.direction, along)));
      if (along > 0 && off < kGrabRadius && along < bestAlong) {
        bestAlong = along;
        best = {p.id, i <= size_t(kSamples) ? float(i) / kSamples : 0.5f};
      }
    }
  }
  return best;
}

}  // namespace pick
