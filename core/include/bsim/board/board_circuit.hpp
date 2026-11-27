#pragma once

#include <array>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "bsim/board/geometry.hpp"
#include "bsim/board/part.hpp"
#include "bsim/devices.hpp"
#include "bsim/solver/simulator.hpp"

namespace bsim {

// The battery wired to the board's rails.
struct Battery {
  static constexpr double kVolts = 9.0;
  static constexpr double kOhms = 1.5;  // internal resistance
  HoleRef plus, minus;
};

// The solver circuit for one arrangement of parts on a board, and the running
// simulation of it. When the arrangement changes, a new BoardCircuit is built;
// changes that keep the wiring (a switch, a value, a knob) are applied in place.
class BoardCircuit {
 public:
  // `previous`, if given, supplies the charge on capacitors that are still there and what chips remember.
  // Its chips are left empty-handed: it is about to be thrown away.
  BoardCircuit(const std::vector<Part>& parts, const Catalog& catalog, const BoardGeometry& geometry,
               const Battery& battery, BoardCircuit* previous);

  // Advances by dt, splitting the step in two (repeatedly) wherever the solver
  // cannot follow it in one go. False if even the smallest step failed.
  bool step(double dt);

  void setSwitch(int id, bool closed);  // a switch's contact, or what a module takes for one (motion, a button)
  void setValue(const Part& part);  // resistance, capacitance, or potentiometer value and position

  double current(const Part& part) const;                    // a to b; collector or drain for a transistor
  std::array<double, 3> legCurrents(const Part& part) const; // into the part at legs a, mid, b
  // The voltage at a hole, relative to the battery's minus. Empty where nothing is plugged into that strip.
  std::optional<double> holeVoltage(const HoleRef& h) const;
  std::array<double, 3> legVoltages(int id) const;           // relative to the battery's minus
  std::vector<double> pinVoltages(int id) const;             // every pin, in pin order
  std::vector<double> lightCurrents(int id) const;           // each LED inside a display or RGB LED
  std::string chipState(int id) const;
  std::vector<std::string> chipConsole(int id) const;
  // A character display's lines and backlight. False for parts without one.
  bool displayText(int id, Chip::DisplayText& out) const;
  double batteryCurrent() const;                             // delivered by the battery

 private:
  // How one part is represented in the circuit.
  struct Wiring {
    Component* main = nullptr;  // the part itself; for a potentiometer, the a-to-wiper half
    Component* aux = nullptr;   // potentiometer: wiper-to-b half. Diode: breakdown path. MOSFET: body diode
    NodeId a = kGround, mid = kGround, b = kGround;
    std::vector<NodeId> pins;        // every leg's node, in pin order
    std::vector<Diode*> lights;      // the LEDs inside a display or an RGB LED
    Chip* chip = nullptr;
    const Relay* relay = nullptr;      // behavioural chips, for their state line
    const Regulator* regulator = nullptr;
    bool changeOver = false;    // a slide switch: main is COM to A, aux is COM to B
    CatalogEntry::Sensor sensor = CatalogEntry::Sensor::None;  // sensors: which law maps level to resistance
    std::string pinout;         // transistors: which terminal each leg is
    bool fet = false, pChannel = false;
  };

  NodeId newNode() { return nextNode_++; }
  const Wiring* wiringOf(int id) const;
  NodeId legFor(const Wiring& w, char terminal, NodeId fallback) const;

  void addBattery(NodeId plus);
  void addDiode(const CatalogEntry& entry, Wiring& w);
  void addBjt(const CatalogEntry& entry, Wiring& w);
  void addFet(const CatalogEntry& entry, Wiring& w);
  void addPotentiometer(const Part& part, Wiring& w);
  void addRgbLed(const Catalog& catalog, const CatalogEntry& entry, Wiring& w);
  void addChip(const Part& part, const CatalogEntry& entry, Wiring& w);
  // A part of another kind that is played by a behavioural model: sensors with electronics, a slide switch.
  void addModule(const Part& part, const CatalogEntry& entry, Wiring& w);
  void addNano(const Part& part, Wiring& w);
  void addOpAmpPair(Wiring& w);
  // One LED of a display, with its series resistance; remembered so its current can be read.
  void addLight(Wiring& w, NodeId anode, NodeId cathode, const DiodeModel& model);
  bool stepBy(double dt, int depth);

  Circuit circuit_;
  static int stripKey(const HoleRef& h) { return h.onRail ? 1000 + int(h.rail) : h.row * 2 + (h.column <= 'e' ? 0 : 1); }
  std::unordered_map<int, NodeId> stripNodes_;  // strips and rails with a leg in them
  Simulator sim_{circuit_};
  VoltageSource* battery_ = nullptr;
  std::unordered_map<int, Wiring> wiring_;  // by part id
  NodeId nextNode_ = 1;
};

}  // namespace bsim
