// Turning numbers into text, and the standard values parts come in.
#pragma once

#include <cctype>
#include <cmath>
#include <string>
#include <vector>

#include <raylib.h>

#include "bsim/board/part.hpp"
#include "gfx.hpp"

namespace format {

inline std::string amps(double a) {
  const double m = std::fabs(a);
  if (m >= 1.0) return TextFormat("%.2f A", a);
  if (m >= 1e-3) return TextFormat("%.2f mA", a * 1e3);
  return TextFormat("%.1f uA", a * 1e6);
}

// A resistance or capacitance, with the right symbol if the font has it.
inline std::string value(const gfx::Renderer& g, const bsim::Part& p) {
  if (p.kind == bsim::PartKind::Capacitor) return TextFormat("%.3g %sF", p.value * 1e6, g.micro());
  if (p.value >= 1e6) return TextFormat("%.3g M%s", p.value / 1e6, g.ohm());
  if (p.value >= 1e3) return TextFormat("%.3g k%s", p.value / 1e3, g.ohm());
  return TextFormat("%.3g %s", p.value, g.ohm());
}

inline std::string lower(std::string s) {
  for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
  return s;
}

inline std::string upper(std::string s) {
  for (char& c : s) c = char(std::toupper(static_cast<unsigned char>(c)));
  return s;
}

// The values a part can be stepped through with [ and ]: E12 resistances, 1-2.2-4.7 capacitances.
inline std::vector<double> standardValues(bsim::PartKind kind) {
  std::vector<double> out;
  if (kind == bsim::PartKind::Resistor || kind == bsim::PartKind::Potentiometer) {
    const double e12[] = {1.0, 1.2, 1.5, 1.8, 2.2, 2.7, 3.3, 3.9, 4.7, 5.6, 6.8, 8.2};
    for (double decade = 10.0; decade < 1e6; decade *= 10.0)
      for (double m : e12) out.push_back(m * decade);
    out.push_back(1e6);
  } else if (kind == bsim::PartKind::Capacitor) {
    for (double decade = 1e-6; decade < 1e-2; decade *= 10.0)
      for (double m : {1.0, 2.2, 4.7}) out.push_back(m * decade);
  }
  return out;
}

}  // namespace format
