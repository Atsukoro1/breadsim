#include "bsim/board/footprint.hpp"

#include <algorithm>
#include <cmath>

#include "bsim/board/geometry.hpp"

namespace bsim {

namespace {

constexpr double kSideSlack = 0.08;    // pitches two bodies may sink into each other sideways
constexpr double kHeightSlack = 0.15;  // ...and in height: a rounded top under a rounded bottom

struct Point {
  double x, z;
};
Point operator+(Point a, Point b) { return {a.x + b.x, a.z + b.z}; }
Point operator-(Point a, Point b) { return {a.x - b.x, a.z - b.z}; }
Point operator*(Point a, double k) { return {a.x * k, a.z * k}; }
double dot(Point a, Point b) { return a.x * b.x + a.z * b.z; }
double length(Point a) { return std::sqrt(dot(a, a)); }
Point at(const HoleRef& h) { return {BoardGeometry::x(h), BoardGeometry::z(h)}; }
Point unit(Point a) {
  const double l = length(a);
  return l > 1e-9 ? a * (1.0 / l) : Point{1.0, 0.0};
}
Point leftOf(Point along) { return {-along.z, along.x}; }  // the way a module standing on a row of legs faces

BodyShape disc(Point centre, double radius, double low, double high) {
  return {centre.x, centre.z, centre.x, centre.z, radius, low, high};
}
BodyShape bar(Point from, Point to, double radius, double low, double high) {
  return {from.x, from.z, to.x, to.z, radius, low, high};
}
// A box `length` along `along` and `width` across it: the bar that fits inside it.
BodyShape slab(Point centre, Point along, double length, double width, double low, double high) {
  if (width > length) {
    std::swap(length, width);
    along = leftOf(along);
  }
  const double half = (length - width) / 2.0;
  return bar(centre - along * half, centre + along * half, width / 2.0, low, high);
}

double segmentDistance(Point p1, Point q1, Point p2, Point q2) {
  // Closest approach of two segments in the plane (Ericson, Real-Time Collision Detection, 5.1.9).
  const Point d1 = q1 - p1, d2 = q2 - p2, r = p1 - p2;
  const double a = dot(d1, d1), e = dot(d2, d2), f = dot(d2, r);
  double s = 0.0, t = 0.0;
  if (a <= 1e-12 && e <= 1e-12) return length(r);
  if (a <= 1e-12) {
    t = std::clamp(f / e, 0.0, 1.0);
  } else {
    const double c = dot(d1, r);
    if (e <= 1e-12) {
      s = std::clamp(-c / a, 0.0, 1.0);
    } else {
      const double b = dot(d1, d2), denom = a * e - b * b;
      s = denom > 1e-12 ? std::clamp((b * f - c * e) / denom, 0.0, 1.0) : 0.0;
      t = (b * s + f) / e;
      if (t < 0.0) {
        t = 0.0;
        s = std::clamp(-c / a, 0.0, 1.0);
      } else if (t > 1.0) {
        t = 1.0;
        s = std::clamp((b - c) / a, 0.0, 1.0);
      }
    }
  }
  return length((p1 + d1 * s) - (p2 + d2 * t));
}

// Legs in a row: a servo, a sensor board, a character display.
std::vector<BodyShape> moduleBody(const std::string& shape, Point a, Point b) {
  const Point mid = (a + b) * 0.5, along = unit(b - a), front = leftOf(along);
  if (shape == "servo")  // the case, and the horn sweeping round above it
    return {slab(mid, along, 4.6, 2.4, 0.4, 3.8), disc(mid + along * 0.9, 2.2, 4.0, 4.5)};
  if (shape == "hcsr04")  // a thin board on edge, with the two transducers standing out in front, clear of low parts
    return {slab(mid, along, 7.6, 0.2, 0.8, 4.2), slab(mid + front * 0.65, along, 7.1, 1.1, 1.2, 3.9)};
  if (shape == "lcd")  // a thin board on edge, and the display's frame on its face
    return {slab(mid, along, 18.0, 0.2, 0.6, 7.8), slab(mid + front * 0.45, along, 16.6, 0.7, 2.1, 7.1)};
  if (shape == "pir") return {disc(mid, 1.7, 0.8, 2.7)};
  if (shape == "slide") return {slab(mid, along, 3.3, 1.1, 0.35, 1.8)};
  if (shape == "7805") return {slab(mid + front * 0.05, along, 3.1, 1.05, 0.95, 4.6)};
  if (shape == "joystick") return {slab(mid, along, 5.2, 4.4, 0.7, 4.0)};
  if (shape == "tmp36") return {disc(mid, 0.9, 0.95, 2.3)};
  return {slab(mid, along, length(b - a) + 0.6, 1.0, 0.4, 1.5)};
}

}  // namespace

std::vector<BodyShape> bodyOf(const CatalogEntry* entry, const std::vector<HoleRef>& pins, double value) {
  if (!entry || pins.size() < 2) return {};
  const Point a = at(pins.front()), b = at(pins.back());
  const Point mid = (a + b) * 0.5, along = unit(b - a);
  const double reach = length(b - a);

  if (entry->package() == Package::Dip) {
    // Pin 1 down its row to the end of the row; the last pin faces pin 1 across the body.
    const Point endOfRow = at(pins[pins.size() / 2 - 1]);
    const Point centre = (endOfRow + b) * 0.5, rows = unit(endOfRow - a);
    const double rowLength = length(endOfRow - a), rowGap = reach;
    if (entry->shape == "nano") return {slab(centre, rows, rowLength + 2.4, rowGap + 0.9, 0.3, 1.9)};
    switch (entry->chip) {
      case ChipType::SevenSegment: return {slab(centre, rows, rowLength + 1.2, rowGap + 1.5, 0.2, 2.55)};
      case ChipType::BarGraph: return {slab(centre, rows, rowLength + 1.0, rowGap - 0.5, 0.35, 1.6)};
      case ChipType::Relay: return {slab(centre, rows, rowLength + 1.0, rowGap + 0.4, 0.0, 1.65)};
      default: return {slab(centre, rows, rowLength + 1.0, rowGap - 0.7, 0.35, 1.27)};
    }
  }
  if (entry->legs > 0) return moduleBody(entry->shape, a, b);

  // A body somewhere along a lead between two legs: `fraction` of the reach, at most `longest`.
  auto onLead = [&](double fraction, double longest, double radius, double height) {
    const double half = std::min(longest / 2.0, reach * fraction);
    return bar(mid - along * half, mid + along * half, radius, height - radius, height + radius);
  };
  switch (entry->kind) {
    case PartKind::Wire: return {};
    case PartKind::Resistor: return {onLead(0.3, 3.0, 0.40, 0.7)};
    case PartKind::Diode: return {onLead(0.25, 2.0, 0.30, 0.7)};
    case PartKind::Capacitor: {
      const double size = std::clamp(0.62 + 0.12 * std::log10(std::max(value, 1e-6) / 1e-6), 0.55, 1.05);
      if (reach < 3.5) return {disc(mid, std::max(size, reach * 0.5 + 0.15), 0.3, 1.7 + size * 1.4)};  // upright can
      return {onLead(0.35, 4.4, 0.78, 1.0)};
    }
    case PartKind::Led:
    case PartKind::RgbLed: return {disc(mid, 0.66, 0.7, 2.45)};  // the lens; the thin flange under it may tuck in
    case PartKind::Switch:
      if (entry->shape == "tilt") return {disc(mid, 0.55, 0.4, 2.4)};
      return {slab(mid, along, reach + 0.7, 2.3, 0.08, 1.5)};
    case PartKind::Transistor:
      if (entry->device == CatalogEntry::Device::Mosfet) return {slab(mid + leftOf(along) * 0.05, along, 3.1, 1.05, 0.95, 4.6)};
      return {disc(mid, 0.9, 0.95, 2.3)};
    case PartKind::Potentiometer: return {disc(mid, 1.55, 0.4, 1.9)};
    case PartKind::Sounder:
      if (entry->sounder == CatalogEntry::Sounder::Speaker) return {disc(mid, std::max(1.5, reach * 0.5 + 0.3), 0.55, 0.73)};
      return {disc(mid, std::max(1.3, reach * 0.5 + 0.3), 0.3, 1.92)};
    case PartKind::Motor: {
      const double radius = std::max(1.2, reach * 0.5 + 0.2);
      return {disc(mid, radius, 0.3, 2.5), disc(mid, radius * 1.25, 3.0, 3.4)};  // the can, and the propeller's sweep
    }
    case PartKind::Sensor:
      if (entry->sensor == CatalogEntry::Sensor::Light) return {disc(mid, 0.8, 0.9, 1.12)};
      if (entry->sensor == CatalogEntry::Sensor::Water) return {slab(mid, along, reach + 0.9, 2.2, 0.49, 0.85)};
      return {disc(mid, 0.5, 0.65, 1.65)};
    case PartKind::Chip: break;
  }
  return {};
}

bool bodiesOverlap(const std::vector<BodyShape>& one, const std::vector<BodyShape>& other) {
  for (const BodyShape& p : one)
    for (const BodyShape& q : other) {
      if (std::min(p.high, q.high) - std::max(p.low, q.low) <= kHeightSlack) continue;  // one passes over the other
      const double apart = segmentDistance({p.ax, p.az}, {p.bx, p.bz}, {q.ax, q.az}, {q.bx, q.bz});
      if (apart < p.radius + q.radius - kSideSlack) return true;
    }
  return false;
}

}  // namespace bsim
