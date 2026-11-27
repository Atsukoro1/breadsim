#include "flow.hpp"

#include <algorithm>
#include <cmath>

#include <raymath.h>

#include "shapes.hpp"

using namespace bsim;
using shapes::lifted;
using shapes::pos;
using shapes::wirePath;

namespace {
constexpr double kSmallestShown = 20e-6;  // amps; below this nothing moves
const Color kBead = {255, 226, 96, 255};
}  // namespace

void FlowBeads::along(gfx::Renderer& g, const std::vector<Vector3>& path, double amps, int key, float seconds, float spacing) {
  const double magnitude = std::fabs(amps);
  if (magnitude < kSmallestShown) return;
  // Speed on a log scale, so microamps still creep and amps do not blur.
  const float speed = float(std::clamp(3.0 + 1.5 * std::log10(magnitude / 1e-3), 0.5, 9.0));
  float& phase = phase_[key];
  phase = std::fmod(phase + (amps > 0 ? speed : -speed) * seconds, spacing);
  if (phase < 0) phase += spacing;

  const float radius = 0.16f + 0.03f * float(std::clamp(std::log10(magnitude / 1e-3) + 1.0, 0.0, 3.0));
  float travelled = 0.0f, next = phase;
  for (size_t i = 1; i < path.size(); ++i) {
    const float segment = Vector3Distance(path[i - 1], path[i]);
    if (segment < 1e-5f) continue;
    while (next <= travelled + segment) {
      g.ball(Vector3Lerp(path[i - 1], path[i], (next - travelled) / segment), radius, kBead, 1.0f, 0.0f);
      next += spacing;
    }
    travelled += segment;
  }
}

void FlowBeads::draw(gfx::Renderer& g, const BoardModel& model, float seconds) {
  // Battery leads: out of the plus terminal, back into the minus.
  along(g, wirePath(shapes::kBatteryPlus, pos(model.batteryPlus())), model.batteryCurrent(), -1, seconds);
  along(g, wirePath(pos(model.batteryMinus()), shapes::kBatteryMinus), model.batteryCurrent(), -2, seconds);

  for (const Part& p : model.parts()) {
    if (p.kind == PartKind::Chip || p.kind == PartKind::RgbLed) continue;  // too many legs to tell a story with beads
    if (p.pins.size() > 2 && !threeLegged(p.kind)) continue;               // modules: likewise
    const Vector3 a = pos(p.a), b = pos(p.b);
    const auto legs = model.legCurrents(p.id);
    if (p.kind == PartKind::Wire) {
      along(g, wirePath(a, b), legs[0], p.id * 4, seconds);
    } else if (threeLegged(p.kind)) {
      // One short run per leg, into or out of the body.
      const Vector3 holes[3] = {a, pos(p.mid), b};
      for (int i = 0; i < 3; ++i) along(g, {lifted(holes[i], -0.1f), lifted(holes[i], 1.0f)}, legs[i], p.id * 4 + i, seconds, 0.55f);
    } else {
      const bool upright = p.kind == PartKind::Capacitor && shapes::radialCapacitor(a, b);
      const float h = upright ? 0.4f : shapes::bodyHeight(p.kind);
      along(g, {a, lifted(a, h), lifted(b, h), b}, legs[0], p.id * 4, seconds);
    }
  }
}
