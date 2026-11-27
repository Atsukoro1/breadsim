#include "bsim/board/geometry.hpp"

#include <cmath>

namespace bsim {

namespace {
using Rail = Breadboard::Rail;
constexpr Rail kRails[] = {Rail::TopPlus, Rail::TopMinus, Rail::BottomPlus, Rail::BottomMinus};
constexpr double kRailZ[] = {-9.0, -8.0, 8.0, 9.0};
}  // namespace

double BoardGeometry::z(const HoleRef& h) {
  if (h.onRail) return kRailZ[static_cast<int>(h.rail)];
  const int c = h.column - 'a';
  return c < 5 ? -5.5 + c : 1.5 + (c - 5);  // a-e on one side of the gap, f-j on the other
}

double BoardGeometry::span(const HoleRef& a, const HoleRef& b) {
  return std::hypot(x(a) - x(b), z(a) - z(b));
}

bool BoardGeometry::exists(const HoleRef& h) const {
  if (h.row < 1 || h.row > rows_) return false;
  // Rails have a gap after every fifth hole, like the real thing.
  return h.onRail ? h.row % 6 != 0 : (h.column >= 'a' && h.column <= 'j');
}

std::optional<HoleRef> BoardGeometry::holeNear(double px, double pz) const {
  const int row = int(std::lround(px));
  if (std::fabs(px - row) > 0.5) return std::nullopt;
  std::optional<HoleRef> best;
  double bestDistance = 0.5;
  auto consider = [&](const HoleRef& h) {
    const double d = std::fabs(pz - z(h));
    if (d < bestDistance && exists(h)) {
      bestDistance = d;
      best = h;
    }
  };
  for (char col = 'a'; col <= 'j'; ++col) consider(HoleRef::strip(col, row));
  for (Rail r : kRails) consider(HoleRef::power(r, row));
  return best;
}

std::vector<HoleRef> BoardGeometry::inlinePins(const HoleRef& a, const HoleRef& b, int count) const {
  std::vector<HoleRef> pins;
  if (count < 2 || std::fabs(span(a, b) - (count - 1)) > 1e-6) return pins;
  for (int i = 0; i < count; ++i) {
    const double t = double(i) / (count - 1);
    const auto hole = holeNear(x(a) + t * (x(b) - x(a)), z(a) + t * (z(b) - z(a)));
    // Each leg must land exactly on a hole, one pitch from the last.
    if (!hole || (i > 0 && std::fabs(span(pins.back(), *hole) - 1.0) > 1e-6)) return {};
    pins.push_back(*hole);
  }
  return pins;
}

std::vector<HoleRef> BoardGeometry::dipPins(const HoleRef& pin1, int count, char topColumn) const {
  std::vector<HoleRef> pins;
  if (pin1.onRail || count < 2 || count % 2 != 0) return pins;
  const int half = count / 2;
  for (int i = 0; i < count; ++i) {
    const HoleRef hole = i < half ? HoleRef::strip(pin1.column, pin1.row + i)
                                  : HoleRef::strip(topColumn, pin1.row + (count - 1 - i));
    if (!exists(hole)) return {};
    pins.push_back(hole);
  }
  return pins;
}

}  // namespace bsim

namespace bsim {

std::vector<HoleRef> BoardGeometry::connected(const HoleRef& h) const {
  std::vector<HoleRef> out;
  if (h.onRail) {
    for (int row = 1; row <= rows_; ++row)
      if (exists(HoleRef::power(h.rail, row))) out.push_back(HoleRef::power(h.rail, row));
  } else {
    const char first = h.column <= 'e' ? 'a' : 'f';
    for (char col = first; col < first + 5; ++col)
      if (exists(HoleRef::strip(col, h.row))) out.push_back(HoleRef::strip(col, h.row));
  }
  return out;
}

std::vector<HoleRef> BoardGeometry::strips() const {
  std::vector<HoleRef> out;
  using Rail = Breadboard::Rail;
  for (Rail rail : {Rail::TopPlus, Rail::TopMinus, Rail::BottomPlus, Rail::BottomMinus})
    for (int row = 1; row <= rows_; ++row)
      if (exists(HoleRef::power(rail, row))) {
        out.push_back(HoleRef::power(rail, row));
        break;
      }
  for (int row = 1; row <= rows_; ++row)
    for (char col : {'a', 'f'}) out.push_back(HoleRef::strip(col, row));
  return out;
}

}  // namespace bsim
