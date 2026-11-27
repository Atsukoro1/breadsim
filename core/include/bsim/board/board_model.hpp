#pragma once

#include <array>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "bsim/board/board_circuit.hpp"
#include "bsim/board/geometry.hpp"
#include "bsim/board/part.hpp"

namespace bsim {

// What is plugged into the breadboard: the document the views draw and the
// editor changes. It owns the catalog the parts come from, enforces where
// parts may go, and keeps a running simulation (a BoardCircuit) of whatever is
// on the board. A 9 V battery is permanently wired to the top plus and bottom
// minus rails.
class BoardModel {
 public:
  static constexpr double kBatteryVolts = Battery::kVolts;
  static constexpr double kBatteryOhms = Battery::kOhms;

  explicit BoardModel(int rows = 30);
  ~BoardModel();

  // ---- the board ----
  int rows() const { return geometry_.rows(); }
  const BoardGeometry& geometry() const { return geometry_; }
  static double x(const HoleRef& h) { return BoardGeometry::x(h); }
  static double z(const HoleRef& h) { return BoardGeometry::z(h); }
  static double span(const HoleRef& a, const HoleRef& b) { return BoardGeometry::span(a, b); }
  bool exists(const HoleRef& h) const { return geometry_.exists(h); }
  std::optional<HoleRef> holeNear(double x, double z) const { return geometry_.holeNear(x, z); }
  HoleRef batteryPlus() const { return battery_.plus; }
  HoleRef batteryMinus() const { return battery_.minus; }

  Catalog& catalog() { return catalog_; }
  const Catalog& catalog() const { return catalog_; }

  // ---- placement rules ----
  bool isFree(const HoleRef& h) const { return isFree(h, -1); }
  // The holes exist and are empty, and the part's legs can reach. Three-legged
  // parts need a and b exactly two holes apart with a free hole between.
  bool canPlace(PartKind kind, const HoleRef& a, const HoleRef& b) const;
  bool canPlace(const std::string& model, const HoleRef& a, const HoleRef& b) const;
  // Every hole a part would occupy with its ends at a and b. Empty if it cannot sit there at all.
  std::vector<HoleRef> pinsOf(const std::string& model, const HoleRef& a, const HoleRef& b) const;
  // Chips are placed with one click: the ends a chip gets when a hole in its first row is clicked.
  std::optional<std::pair<HoleRef, HoleRef>> chipEnds(const std::string& model, const HoleRef& clicked) const;
  // Same rules, but the part's own holes count as empty.
  bool canMove(int id, const HoleRef& a, const HoleRef& b) const;

  // ---- editing ----
  // Each place() returns the new part's id, or -1 if it cannot go there.
  int place(PartKind kind, const HoleRef& a, const HoleRef& b);                // the default part of that kind
  int place(PartKind kind, const HoleRef& a, const HoleRef& b, double value);
  int place(const std::string& model, const HoleRef& a, const HoleRef& b);     // a catalog entry by name
  // Re-plugs a part. It keeps its id, value and state (a capacitor keeps its charge).
  bool move(int id, const HoleRef& a, const HoleRef& b);
  bool remove(int id);
  void clear();
  void setClosed(int id, bool closed);
  void setValue(int id, double value);
  void setPosition(int id, double position);  // potentiometer wiper, or a sensor's light or heat, 0..1
  // Transistors: which terminal each leg is, "CBE" or "GDS". The catalog's order for imported parts is a
  // guess from the part's name, so it can be changed: cyclePinout() moves to the next of the six orders.
  std::string pinoutOf(const Part& p) const;
  void setPinout(int id, const std::string& pinout);
  void cyclePinout(int id);
  // Gives a microcontroller a new program. It starts running from the top.
  void setCode(int id, const std::string& code);

  const std::vector<Part>& parts() const { return parts_; }
  const Part* find(int id) const;
  const CatalogEntry* entryOf(const Part& p) const { return bsim::entryOf(catalog_, p); }

  // ---- simulation ----
  // Runs the simulation forward. Capacitor charge survives edits to the board.
  void advance(double dt, int steps);
  double current(int id) const;  // through the part from a to b; collector or drain current for a transistor
  double voltage(int id) const;  // v(a) - v(b)
  std::array<double, 3> legCurrents(int id) const;  // into the part at legs a, mid and b
  std::array<double, 3> legVoltages(int id) const;  // relative to the battery's minus
  std::vector<double> pinVoltages(int id) const;    // every pin, in pin order
  // Current through each light inside a part: the segments of a display, the colours of an RGB LED.
  std::vector<double> lights(int id) const;
  std::string chipState(int id) const;              // "count 7", "output high", or empty
  std::vector<std::string> chipConsole(int id) const;  // what a microcontroller has printed
  double batteryCurrent() const;                    // delivered by the battery
  double time() const { return time_; }

  // ---- instruments ----
  // Two probes, each on a hole. While a probe is set, its voltage (relative to the battery's
  // minus) is recorded once per step; the last two seconds are kept.
  static constexpr int kProbes = 2;
  static constexpr size_t kProbeSamples = 20000;
  void setProbe(int channel, std::optional<HoleRef> hole);
  std::optional<HoleRef> probe(int channel) const { return probes_[size_t(channel)]; }
  // The voltage at a hole right now; empty if nothing is plugged into its strip.
  std::optional<double> holeVoltage(const HoleRef& h) const;
  // Oldest first. A floating probe records zero.
  const std::vector<float>& probeTrace(int channel) const { return traces_[size_t(channel)]; }
  double stepSeconds() const { return lastStep_; }  // how far apart the samples are
  int failedSteps() const { return failedSteps_; }

  // ---- sound ----
  // One sample per simulated step (so 10 kHz at the usual 0.1 ms step), -1..1,
  // of what the buzzers and speakers on the board are doing. Appended to by
  // advance(); the listener takes them and clears.
  std::vector<float>& sound() { return sound_; }
  bool hasSounders() const;

 private:
  Part* findMutable(int id);
  bool isFree(const HoleRef& h, int ignoreId) const;
  // `entry` is null for wires.
  std::vector<HoleRef> pinsFor(const CatalogEntry* entry, const HoleRef& a, const HoleRef& b) const;
  bool fits(const CatalogEntry* entry, PartKind kind, const HoleRef& a, const HoleRef& b, int ignoreId) const;
  // Holes with no leg in them that the part's body sits on, so nothing else can go there.
  std::vector<HoleRef> coveredBy(const CatalogEntry* entry, const std::vector<HoleRef>& pins) const;
  int add(PartKind kind, const std::string& model, const HoleRef& a, const HoleRef& b, double value);
  void rebuildCircuit();
  void burnOutOverloadedParts();

  BoardGeometry geometry_;
  Battery battery_;
  Catalog catalog_;
  int nextId_ = 1;
  std::vector<Part> parts_;

  std::unique_ptr<BoardCircuit> circuit_;  // null until the first advance()
  bool circuitStale_ = true;               // the parts changed since it was built
  double time_ = 0.0;
  double lastStep_ = 100e-6;
  std::array<std::optional<HoleRef>, kProbes> probes_;
  std::array<std::vector<float>, kProbes> traces_;
  int failedSteps_ = 0;
  std::vector<float> sound_;
  void recordSound(double dt);
};

}  // namespace bsim
