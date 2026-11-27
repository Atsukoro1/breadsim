#pragma once

#include <vector>

#include "bsim/board/hole.hpp"
#include "bsim/catalog/entry.hpp"

namespace bsim {

// One piece of a part's body, seen from above: everything within `radius` of the segment a-b
// (a circle when a and b coincide, otherwise a bar with round ends), between the heights `low`
// and `high` above the board. Units are pitches, as in BoardGeometry.
struct BodyShape {
  double ax, az, bx, bz;
  double radius;
  double low, high;
};

// Where a part's body is, given its legs. The sizes follow the way the app draws each part
// (app/shapes.hpp), so two parts overlap by this rule when their pictures would. Legs are not
// included, and jumper wires (a null entry) have no body: they bend out of the way.
std::vector<BodyShape> bodyOf(const CatalogEntry* entry, const std::vector<HoleRef>& pins, double value);

// True when some piece of one is inside a piece of the other. A little slack is allowed: parts
// that merely touch, or whose rounded edges graze, do not count.
bool bodiesOverlap(const std::vector<BodyShape>& one, const std::vector<BodyShape>& other);

}  // namespace bsim
