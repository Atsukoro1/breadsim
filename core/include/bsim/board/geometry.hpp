#pragma once

#include <optional>
#include <vector>

#include "bsim/board/hole.hpp"

namespace bsim {

// Where the holes are. Units are pitches (2.54 mm): rows run along x, columns
// along z, and the centre gap is at z = 0.
class BoardGeometry {
 public:
  explicit BoardGeometry(int rows) : rows_(rows) {}
  int rows() const { return rows_; }

  static double x(const HoleRef& h) { return h.row; }
  static double z(const HoleRef& h);
  static double span(const HoleRef& a, const HoleRef& b);

  bool exists(const HoleRef& h) const;
  // The hole within half a pitch of a point on the board, if any.
  std::optional<HoleRef> holeNear(double x, double z) const;
  // Every hole joined to this one inside the board: its strip of five, or its whole power rail.
  std::vector<HoleRef> connected(const HoleRef& h) const;
  // The first hole of every strip and rail: one per group of joined holes.
  std::vector<HoleRef> strips() const;
  // The holes of `count` legs in a row, one pitch apart, from a to b. Empty if
  // a and b are not that far apart in a straight line, or a hole is missing.
  std::vector<HoleRef> inlinePins(const HoleRef& a, const HoleRef& b, int count) const;
  // The holes of a DIP package whose pin 1 is at `pin1`: half the pins along
  // pin1's column, the rest back along `topColumn`. Empty if it does not fit.
  std::vector<HoleRef> dipPins(const HoleRef& pin1, int count, char topColumn) const;

 private:
  int rows_;
};

}  // namespace bsim
