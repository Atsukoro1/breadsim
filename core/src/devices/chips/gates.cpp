#include <cstdlib>
#include <sstream>

#include "bsim/devices/chips.hpp"

namespace bsim {

namespace {
constexpr double kSchmittUp = 0.6, kSchmittDown = 0.4;  // fractions of the supply, typical of a 74HC14
}

LogicGates::LogicGates(const std::string& spec, std::vector<NodeId> pins) : ChipOf(std::move(pins), 14, 7) {
  std::istringstream words(spec);
  std::string name;
  words >> name;
  if (name.rfind("schmitt-", 0) == 0) {
    schmitt_ = true;
    name.erase(0, 8);
  }
  function_ = name == "and"   ? Function::And
              : name == "or"  ? Function::Or
              : name == "nor" ? Function::Nor
              : name == "xor" ? Function::Xor
              : name == "not" ? Function::Not
              : name == "buf" ? Function::Buf
                              : Function::Nand;

  // Each remaining word is one gate: "1,2>3".
  for (std::string word; words >> word;) {
    const size_t arrow = word.find('>');
    if (arrow == std::string::npos) continue;
    Gate gate;
    gate.output = std::atoi(word.c_str() + arrow + 1);
    std::istringstream inputs(word.substr(0, arrow));
    for (std::string pin; std::getline(inputs, pin, ',');) gate.inputs.push_back(std::atoi(pin.c_str()));
    if (gate.output > 0 && !gate.inputs.empty()) {
      gate.seen.assign(gate.inputs.size(), false);
      gates_.push_back(gate);
      addOutput(gate.output, false);
    }
  }
}

void LogicGates::update(const Solution& sol, double) {
  for (Gate& gate : gates_) {
    int high = 0;
    for (size_t i = 0; i < gate.inputs.size(); ++i) {
      if (schmitt_) {
        // Two thresholds: an input must pass the far one to change what the gate sees.
        const double v = volts(sol, gate.inputs[i]), vcc = supply(sol);
        if (v > kSchmittUp * vcc) gate.seen[i] = true;
        else if (v < kSchmittDown * vcc) gate.seen[i] = false;
      } else {
        gate.seen[i] = isHigh(sol, gate.inputs[i]);
      }
      high += gate.seen[i];
    }
    const bool all = high == int(gate.inputs.size()), any = high > 0;
    bool out = false;
    switch (function_) {
      case Function::And: out = all; break;
      case Function::Nand: out = !all; break;
      case Function::Or: out = any; break;
      case Function::Nor: out = !any; break;
      case Function::Xor: out = high % 2 == 1; break;
      case Function::Not: out = !any; break;
      case Function::Buf: out = any; break;
    }
    set(gate.output, out);
  }
}

}  // namespace bsim
