#include "bsim/board/storage.hpp"

#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <map>

namespace bsim {

namespace {
using Rail = Breadboard::Rail;
const char* const kRailNames[] = {"T+", "T-", "B+", "B-"};

std::string number(double v) {
  char buffer[40];
  std::snprintf(buffer, sizeof buffer, "%.10g", v);
  return buffer;
}

// A program has spaces and newlines, which a field cannot: everything but
// letters, digits and a few safe marks is written as %XX.
std::string encode(const std::string& text) {
  std::string out;
  for (unsigned char c : text) {
    if (std::isalnum(c) || c == '_' || c == '.' || c == '-' || c == '(' || c == ')' || c == ',') {
      out += char(c);
    } else {
      char hex[4];
      std::snprintf(hex, sizeof hex, "%%%02X", c);
      out += hex;
    }
  }
  return out;
}

std::string decode(const std::string& text) {
  std::string out;
  for (size_t i = 0; i < text.size(); ++i) {
    if (text[i] == '%' && i + 2 < text.size()) {
      out += char(std::strtol(text.substr(i + 1, 2).c_str(), nullptr, 16));
      i += 2;
    } else {
      out += text[i];
    }
  }
  return out;
}
}  // namespace

std::string holeToText(const HoleRef& h) {
  if (h.onRail) return std::string(kRailNames[static_cast<int>(h.rail)]) + std::to_string(h.row);
  return std::string(1, h.column) + std::to_string(h.row);
}

bool holeFromText(std::string_view text, HoleRef& out) {
  if (text.size() < 2) return false;
  size_t digits = 1;
  bool rail = false;
  Rail which = Rail::TopPlus;
  for (int i = 0; i < 4; ++i)
    if (text.substr(0, 2) == kRailNames[i]) {
      rail = true;
      which = static_cast<Rail>(i);
      digits = 2;
    }
  if (digits >= text.size()) return false;
  for (size_t i = digits; i < text.size(); ++i)
    if (text[i] < '0' || text[i] > '9') return false;
  const int row = std::atoi(std::string(text.substr(digits)).c_str());
  out = rail ? HoleRef::power(which, row) : HoleRef::strip(text[0], row);
  return true;
}

std::string saveBoard(const BoardModel& board) {
  std::string out = "breadsim-board 1\n";
  for (const Part& p : board.parts()) {
    if (p.kind == PartKind::Wire) {
      out += "wire a=" + holeToText(p.a) + " b=" + holeToText(p.b) + " color=" + kWireColorNames[p.color] + "\n";
      continue;
    }
    out += "part model=" + encode(p.model) + " a=" + holeToText(p.a) + " b=" + holeToText(p.b);
    if (p.kind == PartKind::Resistor || p.kind == PartKind::Capacitor || p.kind == PartKind::Potentiometer)
      out += " value=" + number(p.value);
    if (p.kind == PartKind::Potentiometer || p.kind == PartKind::Sensor) out += " position=" + number(p.position);
    if (p.kind == PartKind::Switch) out += std::string(" closed=") + (p.closed ? "1" : "0");
    if (!p.pinout.empty()) out += " pinout=" + p.pinout;
    if (!p.code.empty()) out += " code=" + encode(p.code);
    out += "\n";
  }
  return out;
}

LoadResult loadBoard(BoardModel& board, std::string_view text) {
  LoadResult result;
  size_t pos = 0;
  bool header = false;
  while (pos < text.size()) {
    size_t eol = text.find('\n', pos);
    if (eol == std::string_view::npos) eol = text.size();
    std::string_view line = text.substr(pos, eol - pos);
    pos = eol + 1;
    while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.remove_suffix(1);
    if (line.empty() || line[0] == '#') continue;

    if (!header) {
      if (line.substr(0, 14) != "breadsim-board") {
        result.error = "not a breadsim board file";
        return result;
      }
      header = true;
      board.clear();
      board.allowOverlaps(true);  // a board saved before bodies counted may have parts through each other
      continue;
    }

    // "<word> key=value key=value ..."; values have no spaces.
    const size_t space = line.find(' ');
    const std::string_view word = line.substr(0, space);
    std::map<std::string, std::string> fields;
    size_t at = space;
    while (at != std::string_view::npos && at < line.size()) {
      while (at < line.size() && line[at] == ' ') ++at;
      size_t end = line.find(' ', at);
      if (end == std::string_view::npos) end = line.size();
      const std::string_view token = line.substr(at, end - at);
      if (const size_t eq = token.find('='); eq != std::string_view::npos)
        fields[std::string(token.substr(0, eq))] = std::string(token.substr(eq + 1));
      at = end;
    }

    HoleRef a, b;
    int id = -1;
    if (holeFromText(fields["a"], a) && holeFromText(fields["b"], b)) {
      if (word == "wire") id = board.place(PartKind::Wire, a, b);
      else if (word == "part") id = board.place(decode(fields["model"]), a, b);
    }
    if (id < 0) {
      ++result.skipped;
      continue;
    }
    ++result.placed;
    if (fields.count("value")) board.setValue(id, std::atof(fields["value"].c_str()));
    if (fields.count("position")) board.setPosition(id, std::atof(fields["position"].c_str()));
    if (fields.count("closed")) board.setClosed(id, fields["closed"] == "1");
    if (fields.count("color"))
      for (int c = 0; c < kWireColors; ++c)
        if (fields["color"] == kWireColorNames[c]) board.setColor(id, c);
    if (fields.count("pinout")) board.setPinout(id, fields["pinout"]);
    if (fields.count("code")) board.setCode(id, decode(fields["code"]));
  }
  board.allowOverlaps(false);
  result.ok = header;
  if (!header) result.error = "empty file";
  return result;
}

}  // namespace bsim
