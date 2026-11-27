// What each leg of a part is called, for the pin labels printed on the board and for the
// tooltip that says what a hole connects to.
#pragma once

#include <string>

#include "bsim/board/board_model.hpp"

namespace pins {

// The short name printed beside a leg ("OUT", "VCC", "B", "+"), or empty for parts whose legs
// are interchangeable (resistors, wires) and so have nothing worth printing.
inline std::string legName(const bsim::BoardModel& model, const bsim::Part& p, int leg) {
  using bsim::PartKind;
  const bsim::CatalogEntry* e = model.entryOf(p);
  if (!e) return "";
  switch (p.kind) {
    case PartKind::Transistor: {
      const std::string order = model.pinoutOf(p);
      return leg < int(order.size()) ? std::string(1, order[size_t(leg)]) : "";
    }
    case PartKind::Led:
    case PartKind::Diode: return leg == 0 ? "+" : "-";  // anode, cathode
    case PartKind::Chip:
    case PartKind::RgbLed:
    case PartKind::Sensor:
    case PartKind::Switch:
      if (e->pinNames.empty()) return "";
      return leg < int(e->pinNames.size()) ? e->pinNames[size_t(leg)] : "";
    default: return "";
  }
}

// The same, said in full for a tooltip: "555 timer pin 3 OUT", "2N3904 base", "Red LED +".
inline std::string legDescription(const bsim::BoardModel& model, const bsim::Part& p, int leg) {
  using bsim::PartKind;
  const bsim::CatalogEntry* e = model.entryOf(p);
  const std::string label = e ? e->label : "Wire";
  const std::string name = legName(model, p, leg);
  if (p.kind == PartKind::Transistor) {
    const char letter = name.empty() ? '?' : name[0];
    const char* word = letter == 'C' ? "collector" : letter == 'B' ? "base" : letter == 'E' ? "emitter" : letter == 'D' ? "drain"
                       : letter == 'G'                                                         ? "gate"
                       : letter == 'S'                                                         ? "source"
                                                                                               : "leg";
    return label + " " + word;
  }
  if (p.kind == PartKind::Chip && e && e->legs == 0) return label + " pin " + std::to_string(leg + 1) + (name.empty() ? "" : " " + name);
  if (!name.empty()) return label + " " + name;
  return label;
}

}  // namespace pins
