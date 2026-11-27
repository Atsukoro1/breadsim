#pragma once

#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace bsim {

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

}  // namespace bsim
