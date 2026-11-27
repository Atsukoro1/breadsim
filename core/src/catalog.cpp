#include "bsim/catalog.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>

namespace bsim {

namespace {

// Device parameters for the built-in parts, in SPICE .model syntax so they go
// through the same importer as files the user brings. These are the commonly
// published figures for each part; only the DC parameters the solver models
// (IS, N, RS for diodes; IS, BF, BR, NF, NR, CJE, CJC for transistors) are used.
const char* const kBuiltInModels = R"(
* Diodes
.model 1N4148 D(Is=2.52n Rs=.568 N=1.752 Cjo=4p M=.4 tt=20n Iave=200m Vpk=75)
.model 1N4007 D(Is=7.02767n Rs=0.0341512 N=1.80803 Eg=1.05743 Xti=5 Bv=1000
+ Ibv=5e-08 Cjo=1e-11 Vj=0.7 M=0.5 Fc=0.5 Tt=1e-07)
.model 1N5819 D(Is=31.7u Rs=.051 N=1.373 Cjo=110p M=.35 Eg=.69 Xti=2 Iave=1 Vpk=40)
* LEDs; the emission coefficient sets the forward voltage of each colour
.model LED_RED    D(Is=93.2p Rs=42m N=3.73 Bv=4 Ibv=10u Cjo=2.97p Vj=.75 M=.333 Tt=4.32u)
.model LED_YELLOW D(Is=93.2p Rs=42m N=4.10 Bv=4 Ibv=10u)
.model LED_GREEN  D(Is=93.2p Rs=42m N=4.61 Bv=4 Ibv=10u Cjo=2.97p Vj=.75 M=.333 Tt=4.32u)
.model LED_BLUE   D(Is=93.2p Rs=42m N=7.47 Bv=5 Ibv=30u Cjo=2.97p Vj=.75 M=.333 Tt=4.32u)
.model LED_WHITE  D(Is=93.2p Rs=42m N=6.70 Bv=5 Ibv=30u)
* Transistors
.model 2N3904 NPN(Is=1E-14 Vaf=100 Bf=300 Ikf=0.4 Xtb=1.5 Br=4 Cjc=4E-12 Cje=8E-12
+ Rb=20 Rc=0.1 Re=0.1 Tr=250E-9 Tf=350E-12 Itf=1 Vtf=2 Xtf=3)
.model 2N2222 NPN(Is=1E-14 Vaf=100 Bf=200 Ikf=0.3 Xtb=1.5 Br=3 Cjc=8E-12 Cje=25E-12
+ Tr=100E-9 Tf=400E-12 Itf=1 Vtf=2 Xtf=3 Rb=10 Rc=.3 Re=.2)
.model BC547B NPN(Is=2.39E-14 Nf=1.008 Ise=3.545E-15 Ne=1.541 Bf=294.3 Ikf=0.1357
+ Vaf=63.2 Nr=1.004 Isc=6.272E-14 Nc=1.243 Br=7.946 Ikr=0.1144 Var=25.9 Rb=1 Re=0.4683 Rc=0.85)
.model 2N3906 PNP(Is=1E-14 Vaf=100 Bf=200 Ikf=0.4 Xtb=1.5 Br=4 Cjc=4.5E-12 Cje=10E-12
+ Rb=20 Rc=0.1 Re=0.1 Tr=250E-9 Tf=350E-12 Itf=1 Vtf=2 Xtf=3)
.model BC557B PNP(Is=3.83E-14 Nf=1.008 Ise=1.22E-14 Ne=1.528 Bf=344.4 Ikf=0.08039
+ Vaf=21.11 Nr=1.005 Isc=2.85E-13 Nc=1.28 Br=14.84 Ikr=0.047 Var=32.02 Rb=1 Re=0.6202 Rc=0.5713)
)";

std::string lower(std::string_view s) {
  std::string out(s);
  for (char& ch : out) ch = char(std::tolower(static_cast<unsigned char>(ch)));
  return out;
}

std::string upper(std::string_view s) {
  std::string out(s);
  for (char& ch : out) ch = char(std::toupper(static_cast<unsigned char>(ch)));
  return out;
}

std::vector<std::string> splitWords(const std::string& s) {
  std::vector<std::string> words;
  size_t i = 0;
  while (i < s.size()) {
    while (i < s.size() && std::isspace(static_cast<unsigned char>(s[i]))) ++i;
    size_t j = i;
    while (j < s.size() && !std::isspace(static_cast<unsigned char>(s[j]))) ++j;
    if (j > i) words.push_back(s.substr(i, j - i));
    i = j;
  }
  return words;
}

}  // namespace

bool parseSpiceNumber(std::string_view text, double& out) {
  const std::string s(text);
  char* end = nullptr;
  const double base = std::strtod(s.c_str(), &end);
  if (end == s.c_str()) return false;
  const std::string suffix = lower(end);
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

std::vector<SpiceModel> parseSpiceModels(std::string_view text) {
  // Join continuation lines ("+ ...") onto the statement they continue.
  std::vector<std::string> statements;
  size_t pos = 0;
  while (pos <= text.size()) {
    size_t eol = text.find('\n', pos);
    if (eol == std::string_view::npos) eol = text.size();
    std::string line(text.substr(pos, eol - pos));
    pos = eol + 1;
    if (const size_t comment = line.find(';'); comment != std::string::npos) line.erase(comment);
    const size_t start = line.find_first_not_of(" \t\r");
    if (start == std::string::npos || line[start] == '*') continue;
    if (line[start] == '+') {
      if (!statements.empty()) statements.back() += " " + line.substr(start + 1);
    } else {
      statements.push_back(line.substr(start));
    }
  }

  std::vector<SpiceModel> models;
  for (std::string s : statements) {
    if (lower(s.substr(0, 6)) != ".model") continue;
    s.erase(0, 6);
    for (char& ch : s)
      if (ch == '(' || ch == ')' || ch == ',') ch = ' ';
    // Close up "key = value" so each pair is one word.
    std::string tight;
    for (size_t i = 0; i < s.size(); ++i) {
      if (std::isspace(static_cast<unsigned char>(s[i]))) {
        size_t j = i;
        while (j < s.size() && std::isspace(static_cast<unsigned char>(s[j]))) ++j;
        const bool beforeEquals = j < s.size() && s[j] == '=';
        const bool afterEquals = !tight.empty() && tight.back() == '=';
        if (!beforeEquals && !afterEquals) tight += ' ';
        i = j - 1;
      } else {
        tight += s[i];
      }
    }
    const std::vector<std::string> words = splitWords(tight);
    if (words.size() < 2) continue;
    SpiceModel m;
    m.name = words[0];
    m.type = upper(words[1]);
    for (size_t i = 2; i < words.size(); ++i) {
      const size_t eq = words[i].find('=');
      double value = 0.0;
      if (eq == std::string::npos || !parseSpiceNumber(words[i].substr(eq + 1), value)) continue;
      m.params[lower(words[i].substr(0, eq))] = value;
    }
    models.push_back(std::move(m));
  }
  return models;
}

Catalog::Catalog() {
  auto add = [&](const char* name, const char* label, const char* category, const char* description,
                 PartKind kind, double value = 0.0) -> CatalogEntry& {
    CatalogEntry e;
    e.name = name;
    e.label = label;
    e.category = category;
    e.description = description;
    e.kind = kind;
    e.value = value;
    return addEntry(e);
  };

  add("Resistor", "Resistor", "Basics", "470 ohm, change with [ ]", PartKind::Resistor, 470.0);
  add("Capacitor", "Capacitor", "Basics", "100 uF, change with [ ]", PartKind::Capacitor, 100e-6);
  add("Potentiometer", "Potentiometer", "Basics", "10 k, turn with [ ]", PartKind::Potentiometer, 10e3);
  add("Switch", "Switch", "Basics", "click to toggle", PartKind::Switch);

  auto diode = [&](const char* name, const char* description, unsigned color, double maxCurrent) {
    CatalogEntry& e = add(name, name, "Basics", description, PartKind::Diode);
    e.color = color;
    e.maxCurrent = maxCurrent;
  };
  diode("1N4148", "small signal diode", 0xC8641E, 0.45);
  diode("1N4007", "rectifier diode, 1 A", 0x202020, 0.0);
  diode("1N5819", "Schottky diode, low drop", 0x202020, 0.0);

  auto led = [&](const char* name, const char* label, const char* description, unsigned color) {
    CatalogEntry& e = add(name, label, "LEDs", description, PartKind::Led);
    e.color = color;
    e.maxCurrent = 0.05;
  };
  led("LED_RED", "Red LED", "about 1.8 V", 0xFF4632);
  led("LED_YELLOW", "Yellow LED", "about 2.0 V", 0xFFC81E);
  led("LED_GREEN", "Green LED", "about 2.2 V", 0x3CE65A);
  led("LED_BLUE", "Blue LED", "about 3.4 V", 0x3C78FF);
  led("LED_WHITE", "White LED", "about 3.1 V", 0xF0F0FF);

  add("2N3904", "2N3904", "Basics", "NPN transistor, legs E-B-C", PartKind::Transistor).pinout = "EBC";
  add("2N2222", "2N2222", "Basics", "NPN transistor, legs E-B-C", PartKind::Transistor).pinout = "EBC";
  add("BC547B", "BC547B", "Basics", "NPN transistor, legs C-B-E", PartKind::Transistor).pinout = "CBE";
  add("2N3906", "2N3906", "Basics", "PNP transistor, legs E-B-C", PartKind::Transistor).pinout = "EBC";
  add("BC557B", "BC557B", "Basics", "PNP transistor, legs C-B-E", PartKind::Transistor).pinout = "CBE";

  importSpice(kBuiltInModels);
}

CatalogEntry& Catalog::addEntry(CatalogEntry e) {
  index_[lower(e.name)] = entries_.size();
  entries_.push_back(std::move(e));
  return entries_.back();
}

const CatalogEntry* Catalog::find(std::string_view name) const {
  const auto it = index_.find(lower(name));
  return it == index_.end() ? nullptr : &entries_[it->second];
}

CatalogEntry* Catalog::findMutable(std::string_view name) {
  return const_cast<CatalogEntry*>(find(name));
}

const CatalogEntry& Catalog::defaultFor(PartKind kind) const {
  for (const CatalogEntry& e : entries_)
    if (e.kind == kind) return e;
  return entries_.front();
}

int Catalog::importSpice(std::string_view text) {
  int taken = 0;
  for (const SpiceModel& m : parseSpiceModels(text)) {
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
        const bool isLed = lower(m.name).find("led") != std::string::npos;
        fresh.kind = isLed ? PartKind::Led : PartKind::Diode;
        fresh.description = isLed ? "imported LED" : "imported diode";
        fresh.color = isLed ? 0xFF4632 : 0x202020;
        if (isLed) fresh.maxCurrent = 0.05;
      } else {
        fresh.kind = PartKind::Transistor;
        fresh.description = m.type == "PNP" ? "imported PNP, legs E-B-C" : "imported NPN, legs E-B-C";
      }
      e = &addEntry(fresh);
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

namespace {

std::string trim(std::string_view s) {
  const size_t a = s.find_first_not_of(" \t\r\n");
  if (a == std::string_view::npos) return "";
  const size_t b = s.find_last_not_of(" \t\r\n");
  return std::string(s.substr(a, b - a + 1));
}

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
std::map<std::string, double> keyed(std::string_view line) {
  std::map<std::string, double> out;
  size_t pos = 0;
  while ((pos = line.find("=\"", pos)) != std::string_view::npos) {
    size_t start = pos;
    while (start > 0 && (std::isalnum(static_cast<unsigned char>(line[start - 1])) || line[start - 1] == '_')) --start;
    const size_t end = line.find('"', pos + 2);
    if (end == std::string_view::npos) break;
    double value = 0.0;
    if (parseSpiceNumber(line.substr(pos + 2, end - pos - 2), value)) out[lower(line.substr(start, pos - start))] = value;
    pos = end + 1;
  }
  return out;
}

double numberAt(const std::vector<std::string>& values, size_t i, double fallback) {
  double v = fallback;
  if (i < values.size()) parseSpiceNumber(values[i], v);
  return v;
}

// The first current rating in a description such as "75V, 300mA, 4.0ns", in amps.
double ratedCurrent(std::string_view text) {
  for (size_t i = 0; i < text.size(); ++i) {
    if (!std::isdigit(static_cast<unsigned char>(text[i])) || (i > 0 && (std::isalnum(static_cast<unsigned char>(text[i - 1])) || text[i - 1] == '.'))) continue;
    size_t j = i;
    while (j < text.size() && (std::isdigit(static_cast<unsigned char>(text[j])) || text[j] == '.')) ++j;
    const double number = std::strtod(std::string(text.substr(i, j - i)).c_str(), nullptr);
    while (j < text.size() && text[j] == ' ') ++j;
    auto unitIs = [&](std::string_view unit) {
      return text.substr(j, unit.size()) == unit &&
             (j + unit.size() >= text.size() || !std::isalnum(static_cast<unsigned char>(text[j + unit.size()])));
    };
    if (unitIs("mA")) return number * 1e-3;
    if (unitIs("A")) return number;
    i = j;
  }
  return 0.0;
}

// Reverse breakdown from a diode's BV / IBV, when low enough to matter on a bench.
void applyBreakdown(CatalogEntry& e, double bv, double ibv) {
  if (bv <= 0.0 || bv > 60.0) return;
  e.zenerVolts = bv;
  e.zener.is = ibv > 0.0 ? ibv : 1e-3;
  e.zener.n = e.diode.n;
  e.zener.rs = 0.0;
}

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

}  // namespace

int Catalog::importQucs(std::string_view text) {
  // The library's own title decides what its parts are.
  std::string library;
  if (const size_t h = text.find("<Qucs Library"); h != std::string_view::npos) {
    const std::vector<std::string> q = quoted(text.substr(h, text.find('\n', h) - h));
    if (!q.empty()) library = lower(q[0]);
  }
  const bool leds = library.find("led") != std::string::npos;
  const bool zeners = library.find("z-diode") != std::string::npos;
  const bool schottky = library.find("schottky") != std::string::npos;

  int taken = 0;
  size_t pos = 0;
  while ((pos = text.find("<Component ", pos)) != std::string_view::npos) {
    const size_t nameEnd = text.find('>', pos);
    size_t end = text.find("</Component>", pos);
    if (nameEnd == std::string_view::npos) break;
    if (end == std::string_view::npos) end = text.size();
    const std::string name = trim(text.substr(pos + 11, nameEnd - pos - 11));
    const std::string_view block = text.substr(pos, end - pos);
    pos = end;

    // First two non-empty description lines, joined.
    std::string description;
    if (const size_t d0 = block.find("<Description>"); d0 != std::string_view::npos) {
      const size_t d1 = block.find("</Description>", d0);
      std::string_view body = block.substr(d0 + 13, (d1 == std::string_view::npos ? block.size() : d1) - d0 - 13);
      int lines = 0;
      while (!body.empty() && lines < 2) {
        const size_t eol = body.find('\n');
        const std::string line = trim(body.substr(0, eol));
        body = eol == std::string_view::npos ? std::string_view() : body.substr(eol + 1);
        if (line.empty()) continue;
        description += (lines++ ? ", " : "") + line;
      }
    }

    CatalogEntry made;
    bool ok = false;
    if (const size_t t = block.find("<_BJT "); t != std::string_view::npos) {
      const std::vector<std::string> v = quoted(block.substr(t, block.find('\n', t) - t));
      if (v.size() < 23) continue;
      made.kind = PartKind::Transistor;
      made.bjt.pnp = lower(v[0]) == "pnp";
      made.bjt.is = numberAt(v, 1, 0.0);
      made.bjt.nf = numberAt(v, 2, 1.0);
      made.bjt.nr = numberAt(v, 3, 1.0);
      made.bjt.bf = numberAt(v, 12, 0.0);
      made.bjt.br = numberAt(v, 13, 1.0);
      made.bjt.cbe = numberAt(v, 19, 10e-12) + 100e-12;
      made.bjt.cbc = std::max(numberAt(v, 22, 5e-12), 1e-12);
      made.category = made.bjt.pnp ? "PNP transistors" : "NPN transistors";
      // Leg order is not in the library: European BC types are C-B-E, most others E-B-C.
      made.pinout = lower(name).rfind("bc", 0) == 0 ? "CBE" : "EBC";
      if (description.empty()) description = made.bjt.pnp ? "PNP transistor" : "NPN transistor";
      description += made.pinout == "CBE" ? " (legs C-B-E)" : " (legs E-B-C)";
      // A few library entries carry figures no real transistor has (a gain of 0.005,
      // an emission coefficient of 410); those are left out.
      ok = made.bjt.is > 0.0 && made.bjt.bf >= 1.0 && made.bjt.br > 0.0 && made.bjt.nf > 0.0 && made.bjt.nf <= 4.0 &&
           made.bjt.nr > 0.0 && made.bjt.nr <= 4.0;
    } else if (block.find("<_MOSFET ") != std::string_view::npos || block.find("MOSFET:") != std::string_view::npos) {
      // Either one device line, or a subcircuit built around a core MOSFET. Of a
      // subcircuit only that core device is taken: threshold, gain and series
      // resistance. Its package parasitics and nonlinear capacitances are dropped.
      made.kind = PartKind::Transistor;
      made.device = CatalogEntry::Device::Mosfet;
      double vt0 = 0.0, kp = 0.0, w = 1.0, l = 1.0;
      if (const size_t t = block.find("<_MOSFET "); t != std::string_view::npos) {
        const std::vector<std::string> v = quoted(block.substr(t, block.find('\n', t) - t));
        if (v.size() < 13) continue;
        made.fet.pChannel = lower(v[0]) == "pfet";
        vt0 = numberAt(v, 1, 0.0);
        kp = numberAt(v, 2, 0.0);
        made.fet.lambda = numberAt(v, 5, 0.0);
        made.fet.rd = numberAt(v, 6, 0.0);
        made.fet.rs = numberAt(v, 7, 0.0);
        made.fet.is = numberAt(v, 9, 1e-14);
        made.fet.n = numberAt(v, 10, 1.0);
        w = numberAt(v, 11, 1.0);
        l = numberAt(v, 12, 1.0);
      } else {
        const size_t m = block.find("MOSFET:");
        const std::string_view line = block.substr(m, block.find('\n', m) - m);
        std::map<std::string, double> k = keyed(line);
        made.fet.pChannel = lower(line).find("type=\"pfet\"") != std::string::npos;
        vt0 = k.count("vt0") ? k["vt0"] : 0.0;
        kp = k.count("kp") ? k["kp"] : 0.0;
        made.fet.lambda = k.count("lambda") ? k["lambda"] : 0.0;
        made.fet.rd = k.count("rd") ? k["rd"] : 0.0;
        made.fet.rs = k.count("rs") ? k["rs"] : 0.0;
        w = k.count("w") ? k["w"] : 1.0;
        l = k.count("l") ? k["l"] : 1.0;
      }
      made.fet.vt0 = made.fet.pChannel ? -vt0 : vt0;
      made.fet.beta = l > 0.0 ? kp * w / l : 0.0;
      if (made.fet.is <= 0.0) made.fet.is = 1e-14;
      if (made.fet.n <= 0.0) made.fet.n = 1.0;
      made.category = made.fet.pChannel ? "P-MOSFETs" : "N-MOSFETs";
      const std::string key = lower(name);
      made.pinout = key == "2n7000" ? "SGD" : (key == "bs170" || key == "bs250") ? "DGS" : "GDS";
      if (description.empty()) description = made.fet.pChannel ? "p-channel MOSFET" : "n-channel MOSFET";
      description += std::string(" (legs ") + made.pinout[0] + "-" + made.pinout[1] + "-" + made.pinout[2] + ")";
      ok = made.fet.beta > 1e-7 && made.fet.beta < 1e4 && std::fabs(made.fet.vt0) <= 20.0 && made.fet.lambda >= 0.0 &&
           made.fet.lambda < 1.0 && made.fet.rd >= 0.0 && made.fet.rs >= 0.0;
    } else if (const size_t t = block.find("<JFET "); t != std::string_view::npos) {
      const std::vector<std::string> v = quoted(block.substr(t, block.find('\n', t) - t));
      if (v.size() < 8) continue;
      made.kind = PartKind::Transistor;
      made.device = CatalogEntry::Device::Jfet;
      made.fet.jfet = true;
      made.fet.pChannel = lower(v[0]) == "pfet";
      made.fet.vt0 = -std::fabs(numberAt(v, 1, -2.0));  // pinch-off, always negative in the n-channel sense
      made.fet.beta = numberAt(v, 2, 0.0);
      made.fet.lambda = numberAt(v, 3, 0.0);
      made.fet.rd = numberAt(v, 4, 0.0);
      made.fet.rs = numberAt(v, 5, 0.0);
      made.fet.is = numberAt(v, 6, 1e-14);
      made.fet.n = numberAt(v, 7, 1.0);
      made.fet.cgs = 5e-12;
      made.fet.cgd = 5e-12;
      if (made.fet.is <= 0.0) made.fet.is = 1e-14;
      if (made.fet.n <= 0.0) made.fet.n = 1.0;
      made.category = "JFETs";
      made.pinout = "DSG";
      if (description.empty()) description = made.fet.pChannel ? "p-channel JFET" : "n-channel JFET";
      description += " (legs D-S-G)";
      ok = made.fet.beta > 1e-7 && made.fet.beta < 10.0 && made.fet.vt0 < 0.0 && made.fet.vt0 >= -30.0 &&
           made.fet.lambda >= 0.0 && made.fet.lambda < 1.0 && made.fet.rd >= 0.0 && made.fet.rs >= 0.0;
    } else if (const size_t t = block.find("<Diode "); t != std::string_view::npos) {
      const std::vector<std::string> v = quoted(block.substr(t, block.find('\n', t) - t));
      if (v.size() < 10) continue;
      made.kind = PartKind::Diode;
      made.diode.is = numberAt(v, 0, 0.0);
      made.diode.n = numberAt(v, 1, 1.0);
      made.diode.rs = numberAt(v, 9, 0.0);
      applyBreakdown(made, numberAt(v, 15, 0.0), numberAt(v, 16, 1e-3));
      ok = true;
    } else if (block.find(".Def:") != std::string_view::npos) {
      // A small subcircuit: one diode, optionally a second diode plus a source for the breakdown.
      std::map<std::string, double> forward, reverse;
      double source = 0.0;
      int devices = 0;
      size_t line = 0;
      while (line < block.size()) {
        size_t eol = block.find('\n', line);
        if (eol == std::string_view::npos) eol = block.size();
        const std::string l = trim(block.substr(line, eol - line));
        line = eol + 1;
        if (l.rfind("Diode:DZ", 0) == 0) reverse = keyed(l);
        else if (l.rfind("Diode:", 0) == 0) forward = keyed(l), ++devices;
        else if (l.rfind("Vdc:", 0) == 0) source = keyed(l)["u"];
        else if (l.rfind("R:Rleak", 0) == 0 || l.rfind(".Def", 0) == 0 || l.empty() || l[0] == '<') continue;
        else if (l.find(':') != std::string::npos && l.find("=\"") != std::string::npos) ++devices;  // something else
      }
      if (devices != 1 || forward.empty()) continue;
      made.kind = PartKind::Diode;
      made.diode.is = forward.count("is") ? forward["is"] : 0.0;
      made.diode.n = forward.count("n") ? forward["n"] : 1.0;
      made.diode.rs = forward.count("rs") ? forward["rs"] : 0.0;
      if (!reverse.empty()) {
        made.zenerVolts = source;
        made.zener.is = reverse.count("is") ? reverse["is"] : 1e-14;
        made.zener.n = reverse.count("n") ? reverse["n"] : 1.0;
        made.zener.rs = reverse.count("rs") ? reverse["rs"] : 0.0;
      } else {
        applyBreakdown(made, forward.count("bv") ? forward["bv"] : 0.0, forward.count("ibv") ? forward["ibv"] : 1e-3);
      }
      ok = true;
    }
    if (!ok) continue;

    made.name = made.label = name;
    if (made.kind == PartKind::Diode) {
      ok = made.diode.is > 0.0 && made.diode.n > 0.0 && made.diode.rs >= 0.0;
      if (!ok) continue;
      made.category = zeners ? "Zener diodes" : schottky ? "Schottky diodes" : "Diodes";
      made.color = zeners ? 0xB4502A : schottky ? 0x2A2A30 : (made.diode.is > 1e-7 ? 0x8C8C96 : 0xC8641E);
      made.maxCurrent = 2.5 * ratedCurrent(description);
      if (leds) {
        made.kind = PartKind::Led;
        made.category = "LEDs";
        made.maxCurrent = 0.05;
        made.color = 0xFF4632;
        for (const LedLook& look : kLedLooks)
          if (lower(name) == look.key) {
            made.name = look.name;
            made.label = look.label;
            made.color = look.color;
          }
      }
    }
    made.description = description.empty() ? "diode" : description;

    if (CatalogEntry* existing = findMutable(made.name)) {
      // A part we already list: take the library's figures, keep our label and leg order.
      if ((existing->kind == PartKind::Transistor) != (made.kind == PartKind::Transistor)) continue;
      existing->diode = made.diode;
      existing->zener = made.zener;
      existing->zenerVolts = made.zenerVolts;
      if (made.kind == PartKind::Transistor) {
        if (existing->device != made.device) continue;
        if (made.device == CatalogEntry::Device::Bjt) {
          if (existing->bjt.pnp == made.bjt.pnp) existing->bjt = made.bjt;
        } else {
          existing->fet = made.fet;
        }
      }
    } else {
      addEntry(made);
    }
    ++taken;
  }
  return taken;
}

}  // namespace bsim
