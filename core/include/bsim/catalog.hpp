#pragma once

#include <map>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "bsim/components.hpp"

namespace bsim {

enum class PartKind { Wire, Resistor, Led, Capacitor, Switch, Diode, Transistor, Potentiometer };

// One thing you can pick up and plug in.
struct CatalogEntry {
  std::string name;         // unique key, the SPICE model name where there is one ("2N3904")
  std::string label;        // what the user sees ("2N3904")
  std::string category;     // "Basics", "Diodes", "LEDs", "Transistors", "Imported"
  std::string description;  // one short line
  PartKind kind = PartKind::Resistor;
  double value = 0.0;       // default ohms or farads
  DiodeModel diode;
  BjtModel bjt;
  enum class Device { Bjt, Mosfet, Jfet } device = Device::Bjt;  // which kind of transistor
  FetModel fet;
  std::string pinout = "EBC";  // which terminal each leg is, in the order the legs are placed (C B E, or D G S)
  double maxCurrent = 0.0;     // amps; above this a diode or LED burns out. 0 = no limit
  // Reverse breakdown (Zener diodes, and any diode with a low BV): in reverse the
  // part behaves as `zener` in series with a `zenerVolts` source. 0 = none.
  double zenerVolts = 0.0;
  DiodeModel zener;
  unsigned color = 0x808080;   // 0xRRGGBB: LED light, or body colour
};

// One parsed SPICE ".model" statement. Parameter names are lower-case.
struct SpiceModel {
  std::string name;
  std::string type;  // upper-case: "D", "NPN", "PNP", ...
  std::map<std::string, double> params;
};

// Reads a SPICE number with its scale suffix: "2.52n", "1E-14", "4.7k", "1meg", "100pF".
bool parseSpiceNumber(std::string_view text, double& out);

// Finds every .model statement in SPICE source text (continuation lines, comments
// and both "TYPE(a=1 b=2)" and "TYPE a=1 b=2" forms are handled).
std::vector<SpiceModel> parseSpiceModels(std::string_view text);

class Catalog {
 public:
  Catalog();  // the built-in parts

  const std::vector<CatalogEntry>& entries() const { return entries_; }
  const CatalogEntry* find(std::string_view name) const;  // case-insensitive
  const CatalogEntry& defaultFor(PartKind kind) const;

  // Adds diode and transistor models from SPICE text, e.g. a manufacturer's .lib
  // file. A model whose name is already known replaces that part's parameters.
  // Returns how many models were taken.
  int importSpice(std::string_view text);

  // Adds every diode, LED, Zener and bipolar transistor from a Qucs / Qucs-S
  // component library file (the "<Qucs Library ...>" format). Returns how many
  // components were taken; subcircuits and other device types are skipped.
  int importQucs(std::string_view text);

 private:
  CatalogEntry* findMutable(std::string_view name);
  CatalogEntry& addEntry(CatalogEntry e);
  std::vector<CatalogEntry> entries_;
  std::unordered_map<std::string, size_t> index_;  // lower-case name -> position
};

}  // namespace bsim
