#pragma once

#include <string>
#include <vector>

#include "bsim/devices/bjt.hpp"
#include "bsim/devices/diode.hpp"
#include "bsim/devices/fet.hpp"

namespace bsim {

enum class PartKind { Wire, Resistor, Led, Capacitor, Switch, Diode, Transistor, Potentiometer, RgbLed, Chip, Sounder, Sensor, Motor };

// How a part's legs are arranged.
enum class Package {
  TwoLeg,  // two legs that can be spread to reach
  Inline,  // three or more legs in a row, one hole apart
  Dip,     // two rows of pins straddling the board's centre gap
};

// What a PartKind::Chip entry is.
enum class ChipType {
  None,
  SevenSegment,  // a display: LEDs to a common cathode
  BarGraph,      // ten separate LEDs
  Logic,         // a behavioural chip, made by makeChip(chipModel, chipSpec)
  Microcontroller,  // runs the part's program; chipModel says which pin layout
  Relay,            // a coil and a change-over contact in a chip-sized case
  OpAmpDual,     // two op-amps in an 8-pin package (LM358 layout)
};

// One thing you can pick up and plug in.
struct CatalogEntry {
  // Which kind of transistor a PartKind::Transistor entry is.
  enum class Device { Bjt, Mosfet, Jfet };

  std::string name;         // unique key, the model name where there is one ("2N3904")
  std::string label;        // what the user sees
  std::string category;     // "Basics", "LEDs", "Diodes", "NPN transistors", ...
  std::string description;  // one short line
  PartKind kind = PartKind::Resistor;
  double value = 0.0;       // default ohms or farads

  // Electrical model. Which of these applies depends on kind and device.
  DiodeModel diode;
  BjtModel bjt;
  Device device = Device::Bjt;
  FetModel fet;
  // Reverse breakdown (Zener diodes, and any diode with a low BV): in reverse the
  // part behaves as `zener` in series with a `zenerVolts` source. 0 = none.
  double zenerVolts = 0.0;
  DiodeModel zener;

  // Switches: a momentary one (a push button) is closed only while held.
  bool momentary = false;

  // Things that make sound (PartKind::Sounder). Electrically a resistance of `value` ohms.
  enum class Sounder {
    None,
    Buzzer,   // has its own oscillator: give it DC and it beeps
    Speaker,  // plays whatever waveform is put across it
  };
  Sounder sounder = Sounder::None;

  // Resistors that respond to their surroundings (PartKind::Sensor). The part's
  // `position` (0..1) stands for how much light or heat reaches it.
  enum class Sensor { None, Light, Heat, Water };
  Sensor sensor = Sensor::None;
  // The sensor's resistance at a level, and that level in words ("light 70 %", "45 C", "wet 30 %").
  double sensorOhms(double level) const;
  std::string sensorReading(double level) const;

  // Chips and displays (PartKind::Chip). Pins are numbered the datasheet way:
  // 1 at the notch end of the bottom row, counting along it and back along the top.
  ChipType chip = ChipType::None;
  std::string defaultCode;  // microcontrollers: the program a new one starts with
  std::string chipModel;  // for ChipType::Logic: which model, e.g. "555", "74161", "gates"
  std::string chipSpec;   // extra description for that model, e.g. the gate layout
  int pinCount = 2;
  char dipBottom = 'f', dipTop = 'e';  // the columns its two rows of pins sit in
  std::vector<std::string> pinNames;   // one per pin, for the readout

  // Which terminal each leg is, in the order the legs are placed: letters from
  // C B E for a bipolar transistor, D G S for a field-effect one.
  std::string pinout = "EBC";
  double maxCurrent = 0.0;    // amps; above this a diode or LED burns out. 0 = no limit
  unsigned color = 0x808080;  // 0xRRGGBB: LED light, or body colour

  Package package() const {
    if (kind == PartKind::Chip) return Package::Dip;
    if (kind == PartKind::Transistor || kind == PartKind::Potentiometer || kind == PartKind::RgbLed) return Package::Inline;
    return Package::TwoLeg;
  }
  int pins() const {
    if (kind == PartKind::Chip) return pinCount;
    if (kind == PartKind::RgbLed) return 4;
    return package() == Package::Inline ? 3 : 2;
  }
  bool isFet() const { return kind == PartKind::Transistor && device != Device::Bjt; }
  bool isZener() const { return category == "Zener diodes"; }
};

}  // namespace bsim
