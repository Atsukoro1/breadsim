#pragma once

#include <string>
#include <vector>

#include "bsim/board/hole.hpp"
#include "bsim/catalog/catalog.hpp"

namespace bsim {

// One thing plugged into the board.
struct Part {
  int id = -1;
  PartKind kind = PartKind::Wire;
  std::string model;     // catalog entry name; empty for wires
  HoleRef a, b;          // the two end legs; for a diode or LED, a is the anode. For a chip: pin 1 and the last pin
  HoleRef mid;           // second leg of parts with more than two
  std::vector<HoleRef> pins;  // every leg, in pin order (a first)
  double value = 0.0;    // ohms or farads
  double position = 0.5; // potentiometer wiper, 0 at leg a to 1 at leg b
  bool closed = false;   // switches
  bool burnt = false;    // diodes and LEDs that saw too much current; they conduct nothing
  std::string code;      // microcontrollers: the program it runs
  int color = 0;         // wires: which of the kWireColors insulation colours
  std::string pinout;    // transistors: the leg order if it was changed by hand ("EBC"); empty means the catalog's
};

// Jumper wires come in this many colours: red, black, orange, yellow, green, blue, purple, white, teal, pink.
inline constexpr int kWireColors = 10;
inline constexpr const char* kWireColorNames[kWireColors] = {"red",  "black",  "orange", "yellow", "green",
                                                             "blue", "purple", "white",  "teal",   "pink"};

inline bool threeLegged(PartKind kind) {
  return kind == PartKind::Transistor || kind == PartKind::Potentiometer;
}

// How far apart a part's two end legs can be, in pitches.
struct Reach {
  double min, max;
};
Reach reachOf(PartKind kind);

// The catalog entry behind a part; wires have none. An unknown model name
// falls back to the default part of that kind.
const CatalogEntry* entryOf(const Catalog& catalog, const Part& part);

}  // namespace bsim
