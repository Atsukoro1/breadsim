#pragma once

#include <cctype>
#include <cstdlib>
#include <optional>
#include <string>

#include "bsim/catalog/entry.hpp"

namespace bsim {

// Reads a value the way it is written on a bench: "470", "4.7k", "4k7", "1M",
// "100n", "22u", "10 uF", "2R2". Empty if it is not a positive number.
// For a resistance "m" means mega, since nobody types milliohms; for a
// capacitance it means milli.
inline std::optional<double> parseValue(const std::string& text, PartKind kind) {
  std::string digits;
  double scale = 1.0;
  bool scaled = false, done = false;
  const bool farads = kind == PartKind::Capacitor;
  for (size_t i = 0; i < text.size(); ++i) {
    const unsigned char c = static_cast<unsigned char>(text[i]);
    if (c == ' ') continue;
    if (done) {
      // Only a unit may follow: F, R, ohm, or the second byte of a UTF-8 micro or omega.
      continue;
    }
    if (std::isdigit(c) || c == '.' || c == ',') {
      digits += c == ',' ? '.' : char(c);
      continue;
    }
    double factor = 0.0;
    switch (c) {
      case 'p': factor = 1e-12; break;
      case 'n': factor = 1e-9; break;
      case 'u': factor = 1e-6; break;
      case 0xC2: factor = 1e-6; break;  // the first byte of a UTF-8 micro sign
      case 'm': factor = farads ? 1e-3 : 1e6; break;
      case 'k':
      case 'K': factor = 1e3; break;
      case 'M': factor = 1e6; break;
      case 'G': factor = 1e9; break;
      case 'r':
      case 'R': factor = 1.0; break;
      default: break;
    }
    if (factor == 0.0 || scaled) {  // a unit, or something that is not a value at all
      if (c == 'F' || c == 'f' || c == 'o' || c == 'O' || c == 0xCE || c == 0xB5) {
        done = true;
        continue;
      }
      return std::nullopt;
    }
    scale = factor;
    scaled = true;
    // "4k7": the multiplier stands where the decimal point would.
    if (digits.find('.') == std::string::npos && i + 1 < text.size() && std::isdigit(static_cast<unsigned char>(text[i + 1])))
      digits += '.';
    else if (i + 1 < text.size() && !std::isdigit(static_cast<unsigned char>(text[i + 1])))
      done = true;
  }
  if (digits.empty() || digits == ".") return std::nullopt;
  char* end = nullptr;
  const double number = std::strtod(digits.c_str(), &end);
  if (*end != '\0' || number <= 0.0) return std::nullopt;
  // A bare number is ohms, or microfarads: the unit capacitors are usually given in.
  return number * (scaled ? scale : farads ? 1e-6 : 1.0);
}

}  // namespace bsim
