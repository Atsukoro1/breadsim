// SPICE ".model" text: parsing it, and taking diode and transistor models
// from it into the catalog.

#include "bsim/catalog/spice_models.hpp"

#include <cstdlib>

#include "bsim/catalog/catalog.hpp"
#include "text_util.hpp"

namespace bsim {

bool parseSpiceNumber(std::string_view input, double& out) {
  const std::string s(input);
  char* end = nullptr;
  const double base = std::strtod(s.c_str(), &end);
  if (end == s.c_str()) return false;

  const std::string suffix = text::lower(end);
  double scale = 1.0;
  if (suffix.rfind("meg", 0) == 0) scale = 1e6;
  else if (suffix.rfind("mil", 0) == 0) scale = 25.4e-6;
  else if (!suffix.empty()) {
    switch (suffix[0]) {
      case 't': scale = 1e12; break;
      case 'g': scale = 1e9; break;
      case 'k': scale = 1e3; break;
      case 'm': scale = 1e-3; break;
      case 'u': scale = 1e-6; break;
      case 'n': scale = 1e-9; break;
      case 'p': scale = 1e-12; break;
      case 'f': scale = 1e-15; break;
      default: break;  // a bare unit such as "V" or "ohm"
    }
  }
  out = base * scale;
  return true;
}

namespace {

// The statements of a SPICE file: comments dropped, continuation lines ("+ ...") joined.
std::vector<std::string> statements(std::string_view source) {
  std::vector<std::string> out;
  size_t pos = 0;
  while (pos <= source.size()) {
    size_t eol = source.find('\n', pos);
    if (eol == std::string_view::npos) eol = source.size();
    std::string line(source.substr(pos, eol - pos));
    pos = eol + 1;
    if (const size_t comment = line.find(';'); comment != std::string::npos) line.erase(comment);
    const size_t start = line.find_first_not_of(" \t\r");
    if (start == std::string::npos || line[start] == '*') continue;
    if (line[start] == '+') {
      if (!out.empty()) out.back() += " " + line.substr(start + 1);
    } else {
      out.push_back(line.substr(start));
    }
  }
  return out;
}

// Removes the spaces around "=" so each "key = value" becomes one word.
std::string closeUpAssignments(const std::string& s) {
  std::string tight;
  for (size_t i = 0; i < s.size(); ++i) {
    if (!text::isSpace(s[i])) {
      tight += s[i];
      continue;
    }
    size_t j = i;
    while (j < s.size() && text::isSpace(s[j])) ++j;
    const bool beforeEquals = j < s.size() && s[j] == '=';
    const bool afterEquals = !tight.empty() && tight.back() == '=';
    if (!beforeEquals && !afterEquals) tight += ' ';
    i = j - 1;
  }
  return tight;
}

}  // namespace

std::vector<SpiceModel> parseSpiceModels(std::string_view source) {
  std::vector<SpiceModel> models;
  for (std::string s : statements(source)) {
    if (text::lower(s.substr(0, 6)) != ".model") continue;
    s.erase(0, 6);
    for (char& ch : s)
      if (ch == '(' || ch == ')' || ch == ',') ch = ' ';
    const std::vector<std::string> words = text::splitWords(closeUpAssignments(s));
    if (words.size() < 2) continue;

    SpiceModel m;
    m.name = words[0];
    m.type = text::upper(words[1]);
    for (size_t i = 2; i < words.size(); ++i) {
      const size_t eq = words[i].find('=');
      double value = 0.0;
      if (eq == std::string::npos || !parseSpiceNumber(words[i].substr(eq + 1), value)) continue;
      m.params[text::lower(words[i].substr(0, eq))] = value;
    }
    models.push_back(std::move(m));
  }
  return models;
}

int Catalog::importSpice(std::string_view source) {
  int taken = 0;
  for (const SpiceModel& m : parseSpiceModels(source)) {
    const bool diode = m.type == "D";
    const bool bjt = m.type == "NPN" || m.type == "PNP";
    if (!diode && !bjt) continue;

    CatalogEntry* e = findMutable(m.name);
    if (e && (e->kind == PartKind::Diode || e->kind == PartKind::Led) != diode) continue;  // name clash across kinds
    if (!e) {
      CatalogEntry fresh;
      fresh.name = fresh.label = m.name;
      fresh.category = "Imported";
      if (diode) {
        const bool isLed = text::lower(m.name).find("led") != std::string::npos;
        fresh.kind = isLed ? PartKind::Led : PartKind::Diode;
        fresh.description = isLed ? "imported LED" : "imported diode";
        fresh.color = isLed ? 0xFF4632 : 0x202020;
        if (isLed) fresh.maxCurrent = 0.05;
      } else {
        fresh.kind = PartKind::Transistor;
        fresh.description = m.type == "PNP" ? "imported PNP, legs E-B-C" : "imported NPN, legs E-B-C";
      }
      e = &add(fresh);
    }

    auto get = [&](const char* key, double fallback) {
      const auto it = m.params.find(key);
      return it == m.params.end() ? fallback : it->second;
    };
    if (diode) {
      e->diode.is = get("is", 1e-14);
      e->diode.n = get("n", 1.0);
      e->diode.rs = get("rs", 0.0);
    } else {
      e->bjt.pnp = m.type == "PNP";
      e->bjt.is = get("is", 1e-16);
      e->bjt.bf = get("bf", 100.0);
      e->bjt.br = get("br", 1.0);
      e->bjt.nf = get("nf", 1.0);
      e->bjt.nr = get("nr", 1.0);
      // Depletion capacitance from the model, plus a fixed stand-in for the
      // diffusion charge (TF) of a conducting junction, which is not modelled.
      e->bjt.cbe = get("cje", 10e-12) + 100e-12;
      e->bjt.cbc = get("cjc", 5e-12);
    }
    ++taken;
  }
  return taken;
}

}  // namespace bsim
