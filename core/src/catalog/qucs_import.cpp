// Reading Qucs / Qucs-S component library files. A library is a list of
// <Component NAME> blocks; each holds a description and a model, which is
// either one device line with its parameters as quoted values in a fixed
// order, or a small ".Def" subcircuit with key="value" parameters.

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <map>

#include "bsim/catalog/catalog.hpp"
#include "text_util.hpp"

namespace bsim {

namespace {

using text::lower;

// ---- reading values ---------------------------------------------------------

// Every "quoted" string on a line, in order.
std::vector<std::string> quoted(std::string_view line) {
  std::vector<std::string> out;
  size_t pos = 0;
  while ((pos = line.find('"', pos)) != std::string_view::npos) {
    const size_t end = line.find('"', pos + 1);
    if (end == std::string_view::npos) break;
    out.emplace_back(line.substr(pos + 1, end - pos - 1));
    pos = end + 1;
  }
  return out;
}

// key="value" pairs on a line; keys lower-cased, values as numbers.
using Params = std::map<std::string, double>;
Params keyed(std::string_view line) {
  Params out;
  size_t pos = 0;
  while ((pos = line.find("=\"", pos)) != std::string_view::npos) {
    size_t start = pos;
    while (start > 0 && (text::isAlnum(line[start - 1]) || line[start - 1] == '_')) --start;
    const size_t end = line.find('"', pos + 2);
    if (end == std::string_view::npos) break;
    double value = 0.0;
    if (parseSpiceNumber(line.substr(pos + 2, end - pos - 2), value)) out[lower(line.substr(start, pos - start))] = value;
    pos = end + 1;
  }
  return out;
}

double valueOr(const Params& p, const char* key, double fallback) {
  const auto it = p.find(key);
  return it == p.end() ? fallback : it->second;
}

double numberAt(const std::vector<std::string>& values, size_t i, double fallback) {
  double v = fallback;
  if (i < values.size()) parseSpiceNumber(values[i], v);
  return v;
}

// The first current rating in a description such as "75V, 300mA, 4.0ns", in amps. 0 if none.
double ratedCurrent(std::string_view s) {
  for (size_t i = 0; i < s.size(); ++i) {
    const bool startsNumber = text::isDigit(s[i]) && (i == 0 || !(text::isAlnum(s[i - 1]) || s[i - 1] == '.'));
    if (!startsNumber) continue;
    size_t j = i;
    while (j < s.size() && (text::isDigit(s[j]) || s[j] == '.')) ++j;
    const double number = std::strtod(std::string(s.substr(i, j - i)).c_str(), nullptr);
    while (j < s.size() && s[j] == ' ') ++j;
    auto unitIs = [&](std::string_view unit) {
      return s.substr(j, unit.size()) == unit && (j + unit.size() >= s.size() || !text::isAlnum(s[j + unit.size()]));
    };
    if (unitIs("mA")) return number * 1e-3;
    if (unitIs("A")) return number;
    i = j;
  }
  return 0.0;
}

// ---- the file's structure ---------------------------------------------------

// What a library's title says its diodes are.
enum class DiodeLibrary { Plain, Schottky, Zener, Led };

DiodeLibrary diodeLibraryOf(std::string_view file) {
  std::string title;
  if (const size_t h = file.find("<Qucs Library"); h != std::string_view::npos) {
    const std::vector<std::string> q = quoted(text::lineAt(file, h));
    if (!q.empty()) title = lower(q[0]);
  }
  if (title.find("led") != std::string::npos) return DiodeLibrary::Led;
  if (title.find("z-diode") != std::string::npos) return DiodeLibrary::Zener;
  if (title.find("schottky") != std::string::npos) return DiodeLibrary::Schottky;
  return DiodeLibrary::Plain;
}

struct Block {
  std::string name;
  std::string description;  // the first two non-empty lines, joined
  std::string_view body;

  bool has(std::string_view tag) const { return body.find(tag) != std::string_view::npos; }
  // The line starting at the first occurrence of `tag`.
  std::string_view lineWith(std::string_view tag) const { return text::lineAt(body, body.find(tag)); }
};

std::string describe(std::string_view block) {
  const size_t open = block.find("<Description>");
  if (open == std::string_view::npos) return "";
  const size_t close = block.find("</Description>", open);
  std::string_view body = block.substr(open + 13, (close == std::string_view::npos ? block.size() : close) - open - 13);
  std::string out;
  int lines = 0;
  while (!body.empty() && lines < 2) {
    const size_t eol = body.find('\n');
    const std::string line = text::trim(body.substr(0, eol));
    body = eol == std::string_view::npos ? std::string_view() : body.substr(eol + 1);
    if (line.empty()) continue;
    out += (lines++ ? ", " : "") + line;
  }
  return out;
}

std::vector<Block> componentBlocks(std::string_view file) {
  std::vector<Block> blocks;
  size_t pos = 0;
  while ((pos = file.find("<Component ", pos)) != std::string_view::npos) {
    const size_t nameEnd = file.find('>', pos);
    if (nameEnd == std::string_view::npos) break;
    size_t end = file.find("</Component>", pos);
    if (end == std::string_view::npos) end = file.size();
    Block b;
    b.name = text::trim(file.substr(pos + 11, nameEnd - pos - 11));
    b.body = file.substr(pos, end - pos);
    b.description = describe(b.body);
    blocks.push_back(std::move(b));
    pos = end;
  }
  return blocks;
}

std::string legsNote(const std::string& pinout) {
  return std::string(" (legs ") + pinout[0] + "-" + pinout[1] + "-" + pinout[2] + ")";
}

// ---- one reader per device --------------------------------------------------
// Each fills in `e` and returns whether the part is usable.

// Positional parameters of <_BJT>: 0 type, 1 Is, 2 Nf, 3 Nr, 12 Bf, 13 Br, 19 Cje, 22 Cjc.
bool readBjt(const Block& b, CatalogEntry& e) {
  const std::vector<std::string> v = quoted(b.lineWith("<_BJT "));
  if (v.size() < 23) return false;
  e.kind = PartKind::Transistor;
  e.device = CatalogEntry::Device::Bjt;
  e.bjt.pnp = lower(v[0]) == "pnp";
  e.bjt.is = numberAt(v, 1, 0.0);
  e.bjt.nf = numberAt(v, 2, 1.0);
  e.bjt.nr = numberAt(v, 3, 1.0);
  e.bjt.bf = numberAt(v, 12, 0.0);
  e.bjt.br = numberAt(v, 13, 1.0);
  e.bjt.cbe = numberAt(v, 19, 10e-12) + 100e-12;  // plus a stand-in for diffusion charge
  e.bjt.cbc = std::max(numberAt(v, 22, 5e-12), 1e-12);
  e.category = e.bjt.pnp ? "PNP transistors" : "NPN transistors";
  // Leg order is not in the library: European BC types are C-B-E, most others E-B-C.
  e.pinout = lower(b.name).rfind("bc", 0) == 0 ? "CBE" : "EBC";
  if (e.description.empty()) e.description = e.bjt.pnp ? "PNP transistor" : "NPN transistor";
  e.description += legsNote(e.pinout);
  // A few library entries carry figures no real transistor has (a gain of 0.005,
  // an emission coefficient of 410); those are left out.
  return e.bjt.is > 0.0 && e.bjt.bf >= 1.0 && e.bjt.br > 0.0 && e.bjt.nf > 0.0 && e.bjt.nf <= 4.0 && e.bjt.nr > 0.0 &&
         e.bjt.nr <= 4.0;
}

// Either one <_MOSFET> line (0 type, 1 Vt0, 2 Kp, 5 Lambda, 6 Rd, 7 Rs, 9 Is, 10 N,
// 11 W, 12 L), or a subcircuit built around a core "MOSFET:" device. Of a
// subcircuit only that core device is taken: threshold, gain and series
// resistance. Its package parasitics and nonlinear capacitances are dropped.
bool readMosfet(const Block& b, CatalogEntry& e) {
  e.kind = PartKind::Transistor;
  e.device = CatalogEntry::Device::Mosfet;
  double vt0 = 0.0, kp = 0.0, w = 1.0, l = 1.0;
  if (b.has("<_MOSFET ")) {
    const std::vector<std::string> v = quoted(b.lineWith("<_MOSFET "));
    if (v.size() < 13) return false;
    e.fet.pChannel = lower(v[0]) == "pfet";
    vt0 = numberAt(v, 1, 0.0);
    kp = numberAt(v, 2, 0.0);
    e.fet.lambda = numberAt(v, 5, 0.0);
    e.fet.rd = numberAt(v, 6, 0.0);
    e.fet.rs = numberAt(v, 7, 0.0);
    e.fet.is = numberAt(v, 9, 1e-14);
    e.fet.n = numberAt(v, 10, 1.0);
    w = numberAt(v, 11, 1.0);
    l = numberAt(v, 12, 1.0);
  } else {
    const std::string_view line = b.lineWith("MOSFET:");
    const Params k = keyed(line);
    e.fet.pChannel = lower(line).find("type=\"pfet\"") != std::string::npos;
    vt0 = valueOr(k, "vt0", 0.0);
    kp = valueOr(k, "kp", 0.0);
    e.fet.lambda = valueOr(k, "lambda", 0.0);
    e.fet.rd = valueOr(k, "rd", 0.0);
    e.fet.rs = valueOr(k, "rs", 0.0);
    w = valueOr(k, "w", 1.0);
    l = valueOr(k, "l", 1.0);
  }
  e.fet.vt0 = e.fet.pChannel ? -vt0 : vt0;
  e.fet.beta = l > 0.0 ? kp * w / l : 0.0;
  if (e.fet.is <= 0.0) e.fet.is = 1e-14;
  if (e.fet.n <= 0.0) e.fet.n = 1.0;
  e.category = e.fet.pChannel ? "P-MOSFETs" : "N-MOSFETs";
  const std::string key = lower(b.name);
  e.pinout = key == "2n7000" ? "SGD" : (key == "bs170" || key == "bs250") ? "DGS" : "GDS";
  if (e.description.empty()) e.description = e.fet.pChannel ? "p-channel MOSFET" : "n-channel MOSFET";
  e.description += legsNote(e.pinout);
  return e.fet.beta > 1e-7 && e.fet.beta < 1e4 && std::fabs(e.fet.vt0) <= 20.0 && e.fet.lambda >= 0.0 &&
         e.fet.lambda < 1.0 && e.fet.rd >= 0.0 && e.fet.rs >= 0.0;
}

// Positional parameters of <JFET>: 0 type, 1 Vt0, 2 Beta, 3 Lambda, 4 Rd, 5 Rs, 6 Is, 7 N.
bool readJfet(const Block& b, CatalogEntry& e) {
  const std::vector<std::string> v = quoted(b.lineWith("<JFET "));
  if (v.size() < 8) return false;
  e.kind = PartKind::Transistor;
  e.device = CatalogEntry::Device::Jfet;
  e.fet.jfet = true;
  e.fet.pChannel = lower(v[0]) == "pfet";
  e.fet.vt0 = -std::fabs(numberAt(v, 1, -2.0));  // pinch-off, always negative in the n-channel sense
  e.fet.beta = numberAt(v, 2, 0.0);
  e.fet.lambda = numberAt(v, 3, 0.0);
  e.fet.rd = numberAt(v, 4, 0.0);
  e.fet.rs = numberAt(v, 5, 0.0);
  e.fet.is = numberAt(v, 6, 1e-14);
  e.fet.n = numberAt(v, 7, 1.0);
  e.fet.cgs = 5e-12;
  e.fet.cgd = 5e-12;
  if (e.fet.is <= 0.0) e.fet.is = 1e-14;
  if (e.fet.n <= 0.0) e.fet.n = 1.0;
  e.category = "JFETs";
  e.pinout = "DSG";
  if (e.description.empty()) e.description = e.fet.pChannel ? "p-channel JFET" : "n-channel JFET";
  e.description += legsNote(e.pinout);
  return e.fet.beta > 1e-7 && e.fet.beta < 10.0 && e.fet.vt0 < 0.0 && e.fet.vt0 >= -30.0 && e.fet.lambda >= 0.0 &&
         e.fet.lambda < 1.0 && e.fet.rd >= 0.0 && e.fet.rs >= 0.0;
}

// Reverse breakdown from a diode's BV / IBV, when low enough to matter on a bench.
void applyBreakdown(CatalogEntry& e, double bv, double ibv) {
  if (bv <= 0.0 || bv > 60.0) return;
  e.zenerVolts = bv;
  e.zener.is = ibv > 0.0 ? ibv : 1e-3;
  e.zener.n = e.diode.n;
  e.zener.rs = 0.0;
}

// Positional parameters of <Diode>: 0 Is, 1 N, 9 Rs, 15 Bv, 16 Ibv.
bool readDiode(const Block& b, CatalogEntry& e) {
  const std::vector<std::string> v = quoted(b.lineWith("<Diode "));
  if (v.size() < 10) return false;
  e.kind = PartKind::Diode;
  e.diode.is = numberAt(v, 0, 0.0);
  e.diode.n = numberAt(v, 1, 1.0);
  e.diode.rs = numberAt(v, 9, 0.0);
  applyBreakdown(e, numberAt(v, 15, 0.0), numberAt(v, 16, 1e-3));
  return true;
}

// A ".Def" subcircuit holding one diode, and for Zeners a second diode ("DZ")
// in series with a voltage source that together model the breakdown.
bool readDiodeSubcircuit(const Block& b, CatalogEntry& e) {
  Params forward, reverse;
  double source = 0.0;
  int devices = 0;
  size_t at = 0;
  while (at < b.body.size()) {
    size_t eol = b.body.find('\n', at);
    if (eol == std::string_view::npos) eol = b.body.size();
    const std::string line = text::trim(b.body.substr(at, eol - at));
    at = eol + 1;
    if (line.rfind("Diode:DZ", 0) == 0) reverse = keyed(line);
    else if (line.rfind("Diode:", 0) == 0) forward = keyed(line), ++devices;
    else if (line.rfind("Vdc:", 0) == 0) source = valueOr(keyed(line), "u", 0.0);
    else if (line.rfind("R:Rleak", 0) == 0 || line.rfind(".Def", 0) == 0 || line.empty() || line[0] == '<') continue;
    else if (line.find(':') != std::string::npos && line.find("=\"") != std::string::npos) ++devices;  // some other device
  }
  if (devices != 1 || forward.empty()) return false;  // not a plain diode after all

  e.kind = PartKind::Diode;
  e.diode.is = valueOr(forward, "is", 0.0);
  e.diode.n = valueOr(forward, "n", 1.0);
  e.diode.rs = valueOr(forward, "rs", 0.0);
  if (!reverse.empty()) {
    e.zenerVolts = source;
    e.zener.is = valueOr(reverse, "is", 1e-14);
    e.zener.n = valueOr(reverse, "n", 1.0);
    e.zener.rs = valueOr(reverse, "rs", 0.0);
  } else {
    applyBreakdown(e, valueOr(forward, "bv", 0.0), valueOr(forward, "ibv", 1e-3));
  }
  return true;
}

// How each LED in the library is named and coloured in the catalog.
struct LedLook {
  const char* key;
  const char* name;
  const char* label;
  unsigned color;
};
const LedLook kLedLooks[] = {
    {"infrared", "LED_INFRARED", "Infrared LED", 0x501414}, {"red", "LED_RED", "Red LED", 0xFF4632},
    {"yellow", "LED_YELLOW", "Yellow LED", 0xFFC81E},       {"green", "LED_GREEN", "Green LED", 0x3CE65A},
    {"blue", "LED_BLUE", "Blue LED", 0x3C78FF},             {"white", "LED_WHITE", "White LED", 0xF0F0FF},
    {"orange", "LED_ORANGE", "Orange LED", 0xFF8C1E},
};

// Category, colour and rating of a diode, from which library it came out of.
bool finishDiode(CatalogEntry& e, DiodeLibrary library) {
  if (!(e.diode.is > 0.0 && e.diode.n > 0.0 && e.diode.rs >= 0.0)) return false;
  e.maxCurrent = 2.5 * ratedCurrent(e.description);
  switch (library) {
    case DiodeLibrary::Zener:
      e.category = "Zener diodes";
      e.color = 0xB4502A;
      break;
    case DiodeLibrary::Schottky:
      e.category = "Schottky diodes";
      e.color = 0x2A2A30;
      break;
    case DiodeLibrary::Plain:
      e.category = "Diodes";
      e.color = e.diode.is > 1e-7 ? 0x8C8C96 : 0xC8641E;
      break;
    case DiodeLibrary::Led:
      e.kind = PartKind::Led;
      e.category = "LEDs";
      e.maxCurrent = 0.05;
      e.color = 0xFF4632;
      for (const LedLook& look : kLedLooks)
        if (lower(e.name) == look.key) {
          e.name = look.name;
          e.label = look.label;
          e.color = look.color;
        }
      break;
  }
  return true;
}

}  // namespace

int Catalog::importQucs(std::string_view file) {
  const DiodeLibrary library = diodeLibraryOf(file);
  int taken = 0;
  for (const Block& b : componentBlocks(file)) {
    CatalogEntry e;
    e.name = e.label = b.name;
    e.description = b.description;

    bool ok = false;
    if (b.has("<_BJT ")) ok = readBjt(b, e);
    else if (b.has("<_MOSFET ") || b.has("MOSFET:")) ok = readMosfet(b, e);
    else if (b.has("<JFET ")) ok = readJfet(b, e);
    else if (b.has("<Diode ")) ok = readDiode(b, e);
    else if (b.has(".Def:")) ok = readDiodeSubcircuit(b, e);
    if (ok && e.kind == PartKind::Diode) ok = finishDiode(e, library);
    if (!ok) continue;

    if (e.description.empty()) e.description = "diode";
    if (absorb(e)) ++taken;
  }
  return taken;
}

}  // namespace bsim
