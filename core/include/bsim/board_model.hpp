#pragma once

#include <array>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "bsim/catalog.hpp"
#include "bsim/connectivity.hpp"

namespace bsim {

// One hole on the board: either in a terminal strip (column a-j) or on a power rail.
struct HoleRef {
  bool onRail = false;
  Breadboard::Rail rail = Breadboard::Rail::TopPlus;
  char column = 'a';
  int row = 1;

  static HoleRef strip(char column, int row) { return {false, Breadboard::Rail::TopPlus, column, row}; }
  static HoleRef power(Breadboard::Rail rail, int row) { return {true, rail, 'a', row}; }
  bool operator==(const HoleRef& o) const {
    return onRail == o.onRail && row == o.row && (onRail ? rail == o.rail : column == o.column);
  }
};

struct Part {
  int id = -1;
  PartKind kind = PartKind::Wire;
  std::string model;     // catalog entry name; empty for wires
  HoleRef a, b;          // the two end legs; for a diode or LED, a is the anode
  HoleRef mid;           // middle leg of three-legged parts (transistor, potentiometer)
  double value = 0.0;    // ohms or farads
  double position = 0.5; // potentiometer wiper, 0 at leg a to 1 at leg b
  bool closed = false;   // switches
  bool burnt = false;    // diodes and LEDs that saw too much current; they conduct nothing
};

inline bool threeLegged(PartKind kind) {
  return kind == PartKind::Transistor || kind == PartKind::Potentiometer;
}

// What is plugged into the breadboard, and the running simulation of it.
// A 9 V battery is permanently wired to the top plus and bottom minus rails.
// This is the editable document the views draw and the editor changes.
class BoardModel {
 public:
  static constexpr double kBatteryVolts = 9.0;
  static constexpr double kBatteryOhms = 1.5;  // internal resistance

  explicit BoardModel(int rows = 30);
  ~BoardModel();

  int rows() const { return rows_; }
  Catalog& catalog() { return catalog_; }
  const Catalog& catalog() const { return catalog_; }
  HoleRef batteryPlus() const { return HoleRef::power(Breadboard::Rail::TopPlus, 1); }
  HoleRef batteryMinus() const { return HoleRef::power(Breadboard::Rail::BottomMinus, 1); }

  // Geometry in pitches (2.54 mm): rows along x, columns along z, gap at z = 0.
  static double x(const HoleRef& h) { return h.row; }
  static double z(const HoleRef& h);
  static double span(const HoleRef& a, const HoleRef& b);
  // The hole within half a pitch of a point on the board, if any.
  std::optional<HoleRef> holeNear(double x, double z) const;

  bool exists(const HoleRef& h) const;
  bool isFree(const HoleRef& h) const { return isFree(h, -1); }
  // The holes exist and are empty, and the part's legs can reach. Three-legged
  // parts need a and b exactly two holes apart with a free hole between.
  bool canPlace(PartKind kind, const HoleRef& a, const HoleRef& b) const { return fits(kind, a, b, -1); }
  // Same rules, but the part's own holes count as empty.
  bool canMove(int id, const HoleRef& a, const HoleRef& b) const;

  // Each returns the new part's id, or -1 if it cannot go there.
  int place(PartKind kind, const HoleRef& a, const HoleRef& b);                 // the default part of that kind
  int place(PartKind kind, const HoleRef& a, const HoleRef& b, double value);
  int place(const std::string& model, const HoleRef& a, const HoleRef& b);      // a catalog entry by name
  // Re-plugs a part. It keeps its id, value and state (a capacitor keeps its charge).
  bool move(int id, const HoleRef& a, const HoleRef& b);
  bool remove(int id);
  void clear();

  const std::vector<Part>& parts() const { return parts_; }
  const Part* find(int id) const;
  const CatalogEntry* entryOf(const Part& p) const;
  void setClosed(int id, bool closed);
  void setValue(int id, double value);
  void setPosition(int id, double position);  // potentiometer wiper, 0..1

  // Runs the simulation forward. Capacitor charge survives edits to the board.
  void advance(double dt, int steps);
  double current(int id) const;  // through the part from a to b; collector current for a transistor
  double voltage(int id) const;  // v(a) - v(b)
  // Current flowing into the part at legs a, mid and b.
  std::array<double, 3> legCurrents(int id) const;
  // Voltage at legs a, mid and b, relative to the battery's minus.
  std::array<double, 3> legVoltages(int id) const;
  double batteryCurrent() const; // delivered by the battery
  double time() const { return time_; }
  int failedSteps() const { return failedSteps_; }

 private:
  struct Live;
  Part* findMutable(int id);
  bool isFree(const HoleRef& h, int ignoreId) const;
  bool fits(PartKind kind, const HoleRef& a, const HoleRef& b, int ignoreId) const;
  std::optional<HoleRef> middle(const HoleRef& a, const HoleRef& b) const;
  int add(PartKind kind, const std::string& model, const HoleRef& a, const HoleRef& b, double value);
  void rebuild();
  bool stepBy(double dt, int depth);

  int rows_;
  Catalog catalog_;
  int nextId_ = 1;
  std::vector<Part> parts_;
  std::unique_ptr<Live> live_;
  bool dirty_ = true;
  double time_ = 0.0;
  int failedSteps_ = 0;
};

}  // namespace bsim
