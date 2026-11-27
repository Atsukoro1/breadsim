#include "picking.hpp"

#include <raymath.h>

#include "shapes.hpp"

using namespace bsim;
using shapes::lifted;
using shapes::pos;

namespace pick {

namespace {
constexpr int kSamples = 8;           // points taken along a part's length
constexpr float kGrabRadius = 0.75f;  // how close the ray must pass to a point, in pitches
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
