// The app: a window (or browser canvas), an orbit camera, and an editable
// breadboard. All circuit state lives in bsim::BoardModel; this file draws it,
// lays out the interface and turns mouse and keyboard input into edits.

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include <raylib.h>
#include <raymath.h>
#include <rlgl.h>

#include "bsim/board_model.hpp"
#include "bsim/examples.hpp"
#include "bsim/storage.hpp"
#include "gfx.hpp"
#include "shapes.hpp"

#ifdef __EMSCRIPTEN__
#include <emscripten/emscripten.h>
#endif

using namespace bsim;
using gfx::rgb;
using shapes::lifted;
using shapes::pos;
using shapes::wirePath;
using shapes::wirePoint;
using Rail = Breadboard::Rail;

namespace {

constexpr int kRows = 30;
constexpr double kDt = 100e-6;
constexpr int kMaxStepsPerFrame = 400;
const char* const kLibraryFiles[] = {"Diodes", "Diodes_Extended", "DiodesSchottky", "Z-Diodes", "GeDiodes", "LEDs",
                                     "Transistors", "BJT_Extended", "MOSFETs", "NMOSFETs", "PMOSFETs", "JFETs"};

enum class Tool { Select, Wire, Erase, Place };
// What a drag has hold of: one leg, or the whole part.
enum class Grip { LegA, LegB, Body };

// ---- theme: a lab console. Dark glass, cut corners, neon edges ---------------

const Color kGlass = {6, 12, 20, 232};
const Color kCyan = {0, 224, 255, 255};
const Color kText = {208, 240, 255, 255}, kDim = {104, 158, 180, 255}, kFaint = {62, 102, 122, 255};
const Color kAmber = {255, 186, 52, 255}, kRed = {255, 86, 100, 255}, kGreen = {70, 255, 172, 255};
const Color kInk = {3, 16, 24, 255};  // text on a lit button
const Color kWarn = kAmber, kGood = kGreen;

// Either winding, so it is never culled.
void tri(Vector2 a, Vector2 b, Vector2 c, Color col) {
  DrawTriangle(a, b, c, col);
  DrawTriangle(a, c, b, col);
}

// A rectangle with its top-left and bottom-right corners cut off.
void cutFill(Rectangle r, float c, Color col) {
  DrawRectangleRec({r.x, r.y + c, r.width, r.height - 2 * c}, col);
  DrawRectangleRec({r.x + c, r.y, r.width - c, c}, col);
  DrawRectangleRec({r.x, r.y + r.height - c, r.width - c, c}, col);
  tri({r.x + c, r.y}, {r.x, r.y + c}, {r.x + c, r.y + c}, col);
  tri({r.x + r.width - c, r.y + r.height - c}, {r.x + r.width - c, r.y + r.height}, {r.x + r.width, r.y + r.height - c}, col);
}

void cutStroke(Rectangle r, float c, Color col, float thick = 1.2f) {
  const Vector2 pts[] = {{r.x + c, r.y},           {r.x + r.width, r.y},          {r.x + r.width, r.y + r.height - c},
                         {r.x + r.width - c, r.y + r.height}, {r.x, r.y + r.height}, {r.x, r.y + c}};
  for (int i = 0; i < 6; ++i) DrawLineEx(pts[i], pts[(i + 1) % 6], thick, col);
}

// The same outline with a soft halo.
void neon(Rectangle r, float c, Color col) {
  cutStroke(r, c, Fade(col, 0.14f), 5.0f);
  cutStroke(r, c, Fade(col, 0.30f), 2.6f);
  cutStroke(r, c, col, 1.1f);
}

void scanlines(Rectangle r) {
  for (float y = r.y + 1; y < r.y + r.height; y += 3.0f) DrawRectangleRec({r.x, y, r.width, 1.0f}, {0, 0, 0, 34});
}

bool hot(Rectangle r) { return CheckCollisionPointRec(GetMousePosition(), r); }

std::string upper(std::string s) {
  for (char& c : s) c = char(std::toupper(static_cast<unsigned char>(c)));
  return s;
}

// ---- values ----------------------------------------------------------------

// Standard values a part can be stepped through.
std::vector<double> valueSeries(PartKind kind) {
  std::vector<double> out;
  if (kind == PartKind::Resistor || kind == PartKind::Potentiometer) {
    const double e12[] = {1.0, 1.2, 1.5, 1.8, 2.2, 2.7, 3.3, 3.9, 4.7, 5.6, 6.8, 8.2};
    for (double decade = 10.0; decade < 1e6; decade *= 10.0)
      for (double m : e12) out.push_back(m * decade);
    out.push_back(1e6);
  } else if (kind == PartKind::Capacitor) {
    for (double decade = 1e-6; decade < 1e-2; decade *= 10.0)
      for (double m : {1.0, 2.2, 4.7}) out.push_back(m * decade);
  }
  return out;
}

std::string formatAmps(double a) {
  const double m = std::fabs(a);
  if (m >= 1.0) return TextFormat("%.2f A", a);
  if (m >= 1e-3) return TextFormat("%.2f mA", a * 1e3);
  return TextFormat("%.1f uA", a * 1e6);
}

std::string formatWatts(double w) {
  const double m = std::fabs(w);
  if (m >= 1.0) return TextFormat("%.2f W", w);
  if (m >= 1e-3) return TextFormat("%.1f mW", w * 1e3);
  return TextFormat("%.1f uW", w * 1e6);
}

std::string lowered(std::string s) {
  for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
  return s;
}

const char* chipLabel(const std::string& category) {
  if (category == "Schottky diodes") return "Schottky";
  if (category == "Zener diodes") return "Zener";
  if (category == "NPN transistors") return "NPN";
  if (category == "PNP transistors") return "PNP";
  return category.c_str();
}

// ---- app -------------------------------------------------------------------

struct App {
  BoardModel model{kRows};
  gfx::Renderer g;
  Tool tool = Tool::Select;
  std::string placing;           // catalog entry being placed, when tool == Place
  std::optional<HoleRef> first;  // first leg of the part being placed
  int selected = -1;
  int dragId = -1;               // part being dragged, if any
  Grip grip = Grip::Body;
  Vector2 pressPos = {0, 0};
  bool draggingKnob = false;     // the inspector's potentiometer slider

  bool showCurrent = true;
  std::unordered_map<int, float> flowPhase;  // where each path's beads are, in pitches

  // Catalog browsing.
  std::string query;
  bool searchFocus = false;
  std::string category = "All";
  float catalogScroll = 0.0f;
  struct Filtered {
    std::string query, category;
    size_t catalogSize = 0;
    std::vector<size_t> rows;             // indices into the catalog
    std::vector<std::string> categories;  // "All" first
  } filtered;

  std::string toast;
  double toastUntil = 0.0;
  Color toastColor = kGood;

  float yaw = -0.5f, pitch = 0.8f, distance = 54.0f;
  Vector3 target = {9.5f, 0.0f, 1.0f};  // left of the board's middle, so the catalog does not cover it
  float dragged = 0.0f;
  bool pressOnUi = false;
  bool fixedStep = false;  // advance exactly 1/60 s per frame, whatever the real frame time
  int stepsLastFrame = 0;
  float frameSeconds = 1.0f / 60.0f;

  Camera3D camera() const {
    const Vector3 offset = {std::cos(pitch) * std::sin(yaw), std::sin(pitch), std::cos(pitch) * std::cos(yaw)};
    return {Vector3Add(target, Vector3Scale(offset, distance)), target, {0, 1, 0}, 40.0f, CAMERA_PERSPECTIVE};
  }

  void say(const std::string& message, Color color = kGood) {
    toast = message;
    toastColor = color;
    toastUntil = GetTime() + 5.0;
  }

  void resetView() {
    selected = -1;
    first.reset();
    flowPhase.clear();
  }

  void loadExample(int which) {
    resetView();
    if (which == 0) buildBlinker(model);
    else buildSwitchDemo(model);
  }

  // ---- files ----

  int loadLibraries(const char* directory) {
    int total = 0;
    for (const char* file : kLibraryFiles) {
      char* text = LoadFileText(TextFormat("%s/%s.lib", directory, file));
      if (!text) continue;
      total += model.catalog().importQucs(text);
      UnloadFileText(text);
    }
    return total;
  }

  // A dropped or named file can be a saved board or a component library.
  void openFile(const char* path) {
    char* text = LoadFileText(path);
    if (!text) {
      say(TextFormat("Could not read %s", GetFileName(path)), kWarn);
      return;
    }
    const std::string content = text;
    UnloadFileText(text);
    if (content.rfind("breadsim-board", 0) == 0) {
      applyBoard(content, GetFileName(path));
    } else {
      const bool qucs = content.find("<Qucs Library") != std::string::npos;
      const int n = qucs ? model.catalog().importQucs(content) : model.catalog().importSpice(content);
      say(n > 0 ? TextFormat("Added %d component%s from %s", n, n == 1 ? "" : "s", GetFileName(path))
                : TextFormat("No usable diode or transistor models in %s", GetFileName(path)),
          n > 0 ? kGood : kWarn);
    }
  }

  bool applyBoard(const std::string& text, const char* from) {
    const LoadResult r = loadBoard(model, text);
    if (!r.ok) {
      say(TextFormat("%s is not a breadsim board", from), kWarn);
      return false;
    }
    resetView();
    say(r.skipped ? TextFormat("Loaded %d parts from %s; %d could not be placed", r.placed, from, r.skipped)
                  : TextFormat("Loaded %d parts from %s", r.placed, from),
        r.skipped ? kWarn : kGood);
    return true;
  }

  // The save slot: a file beside where the app was started, or the browser's storage.
  std::string slotPath = "breadsim-board.bsim";
  const char* savePath() const { return slotPath.c_str(); }

  void saveSlot() {
    const std::string text = saveBoard(model);
#ifdef __EMSCRIPTEN__
    EM_ASM({ try { localStorage.setItem('breadsim.board', UTF8ToString($0)); } catch (e) {} }, text.c_str());
    say(TextFormat("Saved %d parts in this browser", int(model.parts().size())));
#else
    if (SaveFileText(savePath(), const_cast<char*>(text.c_str())))
      say(TextFormat("Saved %d parts to %s", int(model.parts().size()), GetFileName(savePath())));
    else
      say(TextFormat("Could not write %s", GetFileName(savePath())), kWarn);
#endif
  }

  bool loadSlot(bool quiet = false) {
#ifdef __EMSCRIPTEN__
    char* text = (char*)EM_ASM_PTR({
      var v = null;
      try { v = localStorage.getItem('breadsim.board'); } catch (e) {}
      return v ? stringToNewUTF8(v) : 0;
    });
    if (!text) {
      if (!quiet) say("Nothing saved in this browser yet", kWarn);
      return false;
    }
    const std::string content = text;
    free(text);
    return applyBoard(content, "the saved board");
#else
    if (!FileExists(savePath())) {
      if (!quiet) say(TextFormat("No %s here yet: save first", GetFileName(savePath())), kWarn);
      return false;
    }
    char* text = LoadFileText(savePath());
    const std::string content = text ? text : "";
    if (text) UnloadFileText(text);
    return applyBoard(content, GetFileName(savePath()));
#endif
  }

  // ---- picking ----

  // Where a screen position lands on the board's top face, as (x, z).
  std::optional<Vector2> planeAt(Vector2 screen) const {
    const Ray ray = GetScreenToWorldRay(screen, camera());
    if (ray.direction.y > -1e-4f) return std::nullopt;
    const float t = -ray.position.y / ray.direction.y;
    return Vector2{ray.position.x + t * ray.direction.x, ray.position.z + t * ray.direction.z};
  }

  std::optional<HoleRef> holeAt(Vector2 screen) const {
    const auto p = planeAt(screen);
    return p ? model.holeNear(p->x, p->y) : std::nullopt;
  }

  // Points along a part's body, used to test whether a click hit it.
  static std::vector<Vector3> outline(const Part& p) {
    const Vector3 a = pos(p.a), b = pos(p.b);
    std::vector<Vector3> pts;
    if (p.kind == PartKind::Wire) {
      for (int i = 0; i <= 8; ++i) pts.push_back(wirePoint(a, b, i / 8.0f));
      return pts;
    }
    for (int i = 0; i <= 8; ++i) pts.push_back(lifted(Vector3Lerp(a, b, i / 8.0f), 0.9f));
    const bool tall = p.kind == PartKind::Led || threeLegged(p.kind) ||
                      (p.kind == PartKind::Capacitor && shapes::radialCapacitor(a, b));
    if (tall) pts.push_back(lifted(Vector3Lerp(a, b, 0.5f), 1.7f));
    if (threeLegged(p.kind)) pts.push_back(lifted(Vector3Lerp(a, b, 0.5f), 2.6f));
    return pts;
  }

  struct Hit {
    int id = -1;
    float t = 0.5f;  // where along the part: 0 at leg a, 1 at leg b
  };

  // The part under a screen position (nearest to the camera).
  Hit hitAt(Vector2 screen) const {
    const Ray ray = GetScreenToWorldRay(screen, camera());
    Hit best;
    float bestAlong = 1e9f;
    for (const Part& p : model.parts()) {
      const std::vector<Vector3> points = outline(p);
      for (size_t i = 0; i < points.size(); ++i) {
        const Vector3 v = Vector3Subtract(points[i], ray.position);
        const float along = Vector3DotProduct(v, ray.direction);
        const float off = Vector3Length(Vector3Subtract(v, Vector3Scale(ray.direction, along)));
        if (along > 0 && off < 0.75f && along < bestAlong) {
          bestAlong = along;
          best = {p.id, i <= 8 ? i / 8.0f : 0.5f};
        }
      }
    }
    return best;
  }
  int partAt(Vector2 screen) const { return hitAt(screen).id; }

  // ---- dragging a part, or one of its legs, to new holes ----

  void beginDrag(Vector2 press) {
    const Hit hit = hitAt(press);
    dragId = hit.id;
    const Part* p = model.find(dragId);
    const bool rigid = p && threeLegged(p->kind);  // three legs move together
    grip = rigid ? Grip::Body : hit.t < 0.2f ? Grip::LegA : hit.t > 0.8f ? Grip::LegB : Grip::Body;
    pressPos = press;
  }

  // Where the dragged part's legs would go if released at `mouse`.
  std::optional<std::pair<HoleRef, HoleRef>> dragTarget(Vector2 mouse) const {
    const Part* p = model.find(dragId);
    if (!p) return std::nullopt;
    if (grip != Grip::Body) {
      const auto h = holeAt(mouse);
      if (!h) return std::nullopt;
      return grip == Grip::LegA ? std::pair{*h, p->b} : std::pair{p->a, *h};
    }
    const auto from = planeAt(pressPos), to = planeAt(mouse);
    if (!from || !to) return std::nullopt;
    const float dx = to->x - from->x, dz = to->y - from->y;
    const auto a = model.holeNear(BoardModel::x(p->a) + dx, BoardModel::z(p->a) + dz);
    const auto b = model.holeNear(BoardModel::x(p->b) + dx, BoardModel::z(p->b) + dz);
    if (!a || !b) return std::nullopt;
    return std::pair{*a, *b};
  }

  void endDrag(Vector2 mouse) {
    if (const auto to = dragTarget(mouse); to && model.move(dragId, to->first, to->second)) selected = dragId;
    dragId = -1;
  }

  // ---- editing ----

  void setTool(Tool t, const std::string& entry = "") {
    tool = t;
    placing = entry;
    first.reset();
  }

  PartKind placingKind() const {
    if (tool == Tool::Wire) return PartKind::Wire;
    const CatalogEntry* e = model.catalog().find(placing);
    return e ? e->kind : PartKind::Wire;
  }

  void clickScene(Vector2 mouse) {
    if (tool == Tool::Erase) {
      const int id = partAt(mouse);
      if (id == selected) selected = -1;
      model.remove(id);
    } else if (tool == Tool::Select) {
      selected = partAt(mouse);
      if (const Part* p = model.find(selected); p && p->kind == PartKind::Switch) model.setClosed(p->id, !p->closed);
    } else {
      const auto h = holeAt(mouse);
      if (!h || !model.isFree(*h)) return;
      if (!first) {
        first = h;
        return;
      }
      const int id = tool == Tool::Wire ? model.place(PartKind::Wire, *first, *h) : model.place(placing, *first, *h);
      if (id >= 0) {
        selected = id;
        first.reset();
      }
    }
  }

  void stepValue(int direction) {
    const Part* p = model.find(selected);
    if (!p) return;
    const std::vector<double> series = valueSeries(p->kind);
    if (series.empty()) return;
    int nearest = 0;
    for (int i = 1; i < int(series.size()); ++i)
      if (std::fabs(std::log(series[i] / p->value)) < std::fabs(std::log(series[nearest] / p->value))) nearest = i;
    model.setValue(p->id, series[std::clamp(nearest + direction, 0, int(series.size()) - 1)]);
  }

  void removeSelected() {
    model.remove(selected);
    selected = -1;
  }

  // ---- catalog filtering ----

  const Filtered& visible() {
    const Catalog& cat = model.catalog();
    if (filtered.catalogSize == cat.entries().size() && filtered.query == query && filtered.category == category)
      return filtered;
    filtered.catalogSize = cat.entries().size();
    filtered.query = query;
    filtered.category = category;
    filtered.rows.clear();
    filtered.categories = {"All"};
    const std::string needle = lowered(query);
    for (size_t i = 0; i < cat.entries().size(); ++i) {
      const CatalogEntry& e = cat.entries()[i];
      if (std::find(filtered.categories.begin(), filtered.categories.end(), e.category) == filtered.categories.end())
        filtered.categories.push_back(e.category);
      if (category != "All" && e.category != category) continue;
      if (!needle.empty() && lowered(e.label).find(needle) == std::string::npos &&
          lowered(e.description).find(needle) == std::string::npos && lowered(e.name).find(needle) == std::string::npos &&
          lowered(e.category).find(needle) == std::string::npos)
        continue;
      filtered.rows.push_back(i);
    }
    catalogScroll = 0.0f;
    return filtered;
  }

  // ---- layout ----

  static constexpr float kTop = 54.0f, kSideW = 312.0f, kInspW = 286.0f, kStatusH = 30.0f, kPad = 10.0f, kRowH = 44.0f;
  float W() const { return float(GetScreenWidth()); }
  float H() const { return float(GetScreenHeight()); }

  enum Action { ToolSelect, ToolWire, ToolErase, Flow, ExampleBlinker, ExampleSwitch, ClearBoard, Save, Load };
  struct TopButton {
    const char* label;
    Rectangle r;
    Action action;
  };
  std::vector<TopButton> topButtons() const {
    std::vector<TopButton> out;
    float x = 252.0f;
    for (const auto& [label, action] : {std::pair{"SELECT", ToolSelect}, std::pair{"WIRE", ToolWire}, std::pair{"ERASE", ToolErase}}) {
      out.push_back({label, {x, 11, 86, 32}, action});
      x += 92;
    }
    x = W() - kPad;
    auto fromRight = [&](const char* label, Action action, float gap) {
      const float w = g.width(label, 13) + 26.0f;
      x -= w;
      out.push_back({label, {x, 11, w, 32}, action});
      x -= gap;
    };
    fromRight("LOAD", Load, 8);
    fromRight("SAVE", Save, 22);
    fromRight("CLEAR", ClearBoard, 8);
    fromRight("DEMO: SWITCH", ExampleSwitch, 8);
    fromRight("DEMO: BLINKER", ExampleBlinker, 22);
    fromRight("CURRENT FLOW", Flow, 0);
    return out;
  }

  Rectangle sidebar() const { return {kPad, kTop + kPad, kSideW, H() - kTop - kStatusH - 2 * kPad}; }
  Rectangle searchBox() const { return {sidebar().x + 12, sidebar().y + 44, kSideW - 24, 30}; }

  struct Chip {
    std::string category;
    Rectangle r;
  };
  std::vector<Chip> chips(const std::vector<std::string>& categories) const {
    std::vector<Chip> out;
    const float left = sidebar().x + 12, right = sidebar().x + kSideW - 12;
    float x = left, y = searchBox().y + searchBox().height + 10;
    for (const std::string& c : categories) {
      const float w = g.width(upper(chipLabel(c)).c_str(), 11) + 18.0f;
      if (x + w > right) {
        x = left;
        y += 27;
      }
      out.push_back({c, {x, y, w, 22}});
      x += w + 6;
    }
    return out;
  }
  Rectangle listArea(const std::vector<Chip>& c) const {
    const float top = (c.empty() ? searchBox().y + 40 : c.back().r.y + 22) + 12;
    return {sidebar().x + 6, top, kSideW - 12, sidebar().y + sidebar().height - top - 8};
  }
  Rectangle rowRect(const Rectangle& area, int i) const {
    return {area.x, area.y + kRowH * i - catalogScroll, area.width - 8, kRowH - 4};
  }

  struct Inspector {
    Rectangle box{}, scope{}, minus{}, plus{}, slider{}, toggle{}, remove{};
    bool hasValue = false, hasSlider = false, hasToggle = false;
    std::vector<std::pair<std::string, std::string>> readings;
  };

  std::string formatValue(const Part& p) const {
    if (p.kind == PartKind::Capacitor) return TextFormat("%.3g %sF", p.value * 1e6, g.micro());
    if (p.value >= 1e6) return TextFormat("%.3g M%s", p.value / 1e6, g.ohm());
    if (p.value >= 1e3) return TextFormat("%.3g k%s", p.value / 1e3, g.ohm());
    return TextFormat("%.3g %s", p.value, g.ohm());
  }

  Inspector inspector() const {
    Inspector in;
    const Part* p = model.find(selected);
    if (!p) return in;
    const CatalogEntry* e = model.entryOf(*p);
    const double i = model.current(p->id), v = model.voltage(p->id);
    auto add = [&](const char* k, const std::string& val) { in.readings.push_back({k, val}); };
    switch (p->kind) {
      case PartKind::Wire: add("Current", formatAmps(i)); break;
      case PartKind::Resistor:
        add("Voltage", TextFormat("%.2f V", v));
        add("Current", formatAmps(i));
        add("Power", formatWatts(v * i));
        break;
      case PartKind::Capacitor:
        add("Voltage", TextFormat("%.2f V", v));
        add("Current", formatAmps(i));
        break;
      case PartKind::Switch:
        add("State", p->closed ? "closed" : "open");
        add("Current", formatAmps(i));
        break;
      case PartKind::Diode:
      case PartKind::Led:
        if (p->burnt) add("State", "burnt out");
        add("Voltage", TextFormat("%.2f V", v));
        add("Current", formatAmps(i));
        add("Power", formatWatts(v * i));
        if (e->zenerVolts > 0.0 && e->category == "Zener diodes") add("Breaks down", "in reverse");
        break;
      case PartKind::Potentiometer:
        add("Wiper", TextFormat("%.2f V", model.legVoltages(p->id)[1]));
        add("Position", TextFormat("%d %%", int(std::lround(p->position * 100))));
        add("Current", formatAmps(i));
        break;
      case PartKind::Transistor: {
        const auto amps = model.legCurrents(p->id), volts = model.legVoltages(p->id);
        // Terminals in the order (collector, base, emitter) or (drain, gate, source).
        const bool fet = e->device != CatalogEntry::Device::Bjt;
        const char* names = fet ? "DGS" : "CBE";
        double amp[3] = {0, 0, 0}, volt[3] = {0, 0, 0};
        for (int k = 0; k < 3 && k < int(e->pinout.size()); ++k)
          for (int t = 0; t < 3; ++t)
            if (e->pinout[k] == names[t]) amp[t] = amps[k], volt[t] = volts[k];
        if (fet) {
          add("Drain", formatAmps(amp[0]));
          add("Vgs", TextFormat("%.2f V", volt[1] - volt[2]));
          add("Vds", TextFormat("%.2f V", volt[0] - volt[2]));
        } else {
          add("Collector", formatAmps(amp[0]));
          add("Base", formatAmps(amp[1]));
          add("Vce", TextFormat("%.2f V", volt[0] - volt[2]));
        }
        add("Legs", TextFormat("%c - %c - %c", e->pinout[0], e->pinout[1], e->pinout[2]));
        break;
      }
    }
    in.hasValue = p->kind == PartKind::Resistor || p->kind == PartKind::Capacitor || p->kind == PartKind::Potentiometer;
    in.hasSlider = p->kind == PartKind::Potentiometer;
    in.hasToggle = p->kind == PartKind::Switch;

    const float x = W() - kInspW - kPad, y = kTop + kPad, inner = kInspW - 28;
    float cy = y + 92 + 24.0f * float(in.readings.size()) + 6;
    in.scope = {x + 14, cy, inner, 86};
    cy += 98;
    if (in.hasValue) {
      in.minus = {x + 14, cy, 36, 30};
      in.plus = {x + 14 + inner - 36, cy, 36, 30};
      cy += 40;
    }
    if (in.hasSlider) {
      in.slider = {x + 22, cy, inner - 16, 22};
      cy += 34;
    }
    if (in.hasToggle) {
      in.toggle = {x + 14, cy, inner, 32};
      cy += 42;
    }
    in.remove = {x + 14, cy, inner, 30};
    in.box = {x, y, kInspW, cy + 46 - y};
    return in;
  }

  bool overUi(Vector2 m) const {
    if (m.y < kTop || m.y > H() - kStatusH) return true;
    if (CheckCollisionPointRec(m, sidebar())) return true;
    const Inspector in = inspector();
    return in.box.width > 0 && CheckCollisionPointRec(m, in.box);
  }

  void setKnob(Vector2 mouse) {
    const Inspector in = inspector();
    if (in.hasSlider) model.setPosition(selected, (mouse.x - in.slider.x) / in.slider.width);
  }

  void act(Action a) {
    switch (a) {
      case ToolSelect: setTool(Tool::Select); break;
      case ToolWire: setTool(Tool::Wire); break;
      case ToolErase: setTool(Tool::Erase); break;
      case Flow: showCurrent = !showCurrent; break;
      case ExampleBlinker: loadExample(0); break;
      case ExampleSwitch: loadExample(1); break;
      case ClearBoard:
        model.clear();
        resetView();
        break;
      case Save: saveSlot(); break;
      case Load: loadSlot(); break;
    }
  }

  void clickUi(Vector2 mouse) {
    for (const TopButton& b : topButtons())
      if (CheckCollisionPointRec(mouse, b.r)) act(b.action);

    searchFocus = CheckCollisionPointRec(mouse, searchBox());
    const Filtered& f = visible();
    const std::vector<Chip> cs = chips(f.categories);
    for (const Chip& c : cs)
      if (CheckCollisionPointRec(mouse, c.r)) {
        category = c.category;
        return;
      }
    const Rectangle area = listArea(cs);
    if (CheckCollisionPointRec(mouse, area))
      for (int i = 0; i < int(f.rows.size()); ++i)
        if (CheckCollisionPointRec(mouse, rowRect(area, i))) setTool(Tool::Place, model.catalog().entries()[f.rows[i]].name);

    const Inspector in = inspector();
    if (in.box.width > 0) {
      if (in.hasValue && CheckCollisionPointRec(mouse, in.minus)) stepValue(-1);
      if (in.hasValue && CheckCollisionPointRec(mouse, in.plus)) stepValue(+1);
      if (in.hasToggle && CheckCollisionPointRec(mouse, in.toggle))
        if (const Part* p = model.find(selected)) model.setClosed(p->id, !p->closed);
      if (CheckCollisionPointRec(mouse, in.remove)) removeSelected();
    }
  }

  void input() {
    const Vector2 mouse = GetMousePosition();
    const bool ctrl = IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL) || IsKeyDown(KEY_LEFT_SUPER);

    if (searchFocus) {
      for (int c = GetCharPressed(); c > 0; c = GetCharPressed())
        if (c >= 32 && c < 127 && query.size() < 28) query += char(c);
      if ((IsKeyPressed(KEY_BACKSPACE) || IsKeyPressedRepeat(KEY_BACKSPACE)) && !query.empty()) query.pop_back();
      if (IsKeyPressed(KEY_ENTER)) searchFocus = false;
      if (IsKeyPressed(KEY_ESCAPE)) {
        searchFocus = false;
        query.clear();
      }
    } else {
      if (ctrl && IsKeyPressed(KEY_S)) saveSlot();
      else if (ctrl && IsKeyPressed(KEY_O)) loadSlot();
      else {
        if (IsKeyPressed(KEY_ONE)) setTool(Tool::Select);
        if (IsKeyPressed(KEY_TWO)) setTool(Tool::Wire);
        if (IsKeyPressed(KEY_THREE)) setTool(Tool::Erase);
        if (IsKeyPressed(KEY_C)) showCurrent = !showCurrent;
        if (IsKeyPressed(KEY_SLASH)) {
          searchFocus = true;
          while (GetCharPressed() > 0) {}
        }
        if (IsKeyPressed(KEY_DELETE) || IsKeyPressed(KEY_BACKSPACE)) removeSelected();
        if (IsKeyPressed(KEY_LEFT_BRACKET)) nudge(-1);
        if (IsKeyPressed(KEY_RIGHT_BRACKET)) nudge(+1);
        if (IsKeyPressed(KEY_SPACE)) toggleSwitch();
      }
      if (IsKeyPressed(KEY_ESCAPE)) {
        if (first) first.reset();
        else setTool(Tool::Select);
      }
    }
    if (IsMouseButtonPressed(MOUSE_BUTTON_RIGHT)) {
      if (first) first.reset();
      else setTool(Tool::Select);
    }

    if (IsFileDropped()) {
      const FilePathList files = LoadDroppedFiles();
      for (unsigned i = 0; i < files.count; ++i) openFile(files.paths[i]);
      UnloadDroppedFiles(files);
    }

    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
      dragged = 0.0f;
      pressOnUi = overUi(mouse);
      dragId = -1;
      const Inspector in = inspector();
      draggingKnob = in.hasSlider && CheckCollisionPointRec(mouse, {in.slider.x - 8, in.slider.y - 4, in.slider.width + 16, in.slider.height + 8});
      if (!pressOnUi && tool == Tool::Select) beginDrag(mouse);
      if (!pressOnUi) searchFocus = false;
    }
    if (IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
      const Vector2 d = GetMouseDelta();
      dragged += std::fabs(d.x) + std::fabs(d.y);
      if (draggingKnob) {
        setKnob(mouse);
      } else if (!pressOnUi && dragged >= 5.0f && dragId < 0) {  // dragging empty space orbits; dragging a part moves it
        yaw -= d.x * 0.006f;
        pitch = std::clamp(pitch + d.y * 0.006f, 0.12f, 1.5f);
      }
    }
    const float wheel = GetMouseWheelMove();
    if (CheckCollisionPointRec(mouse, sidebar())) {
      const Filtered& f = visible();
      const Rectangle area = listArea(chips(f.categories));
      const float overflow = kRowH * float(f.rows.size()) - area.height;
      catalogScroll = std::clamp(catalogScroll - wheel * 92.0f, 0.0f, std::max(0.0f, overflow));
    } else if (!overUi(mouse)) {
      distance = std::clamp(distance * std::pow(0.9f, wheel), 10.0f, 110.0f);
    }

    if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
      if (draggingKnob) {
        draggingKnob = false;
      } else if (dragged >= 5.0f) {
        if (dragId >= 0) endDrag(mouse);
      } else if (pressOnUi) {
        clickUi(mouse);
      } else {
        clickScene(mouse);
      }
      dragId = -1;
    }
  }

  // [ and ]: a value for most parts, the knob for a potentiometer.
  void nudge(int direction) {
    const Part* p = model.find(selected);
    if (p && p->kind == PartKind::Potentiometer) model.setPosition(p->id, p->position + 0.05 * direction);
    else stepValue(direction);
  }

  // Toggles the selected switch, or the first one on the board.
  void toggleSwitch() {
    const Part* sw = model.find(selected);
    if (!sw || sw->kind != PartKind::Switch) {
      sw = nullptr;
      for (const Part& p : model.parts())
        if (p.kind == PartKind::Switch) {
          sw = &p;
          break;
        }
    }
    if (sw) model.setClosed(sw->id, !sw->closed);
  }

  // ---- current flow ----

  // Beads travelling along a path in the direction of conventional current,
  // faster for more current (on a log scale, so microamps still creep).
  void flow(const std::vector<Vector3>& path, double amps, int key, float spacing = 1.3f) {
    const double magnitude = std::fabs(amps);
    if (magnitude < 20e-6) return;
    const float speed = float(std::clamp(3.0 + 1.5 * std::log10(magnitude / 1e-3), 0.5, 9.0));
    float& phase = flowPhase[key];
    phase = std::fmod(phase + (amps > 0 ? speed : -speed) * frameSeconds, spacing);
    if (phase < 0) phase += spacing;

    const float radius = 0.16f + 0.03f * float(std::clamp(std::log10(magnitude / 1e-3) + 1.0, 0.0, 3.0));
    float travelled = 0.0f, next = phase;
    for (size_t i = 1; i < path.size(); ++i) {
      const float segment = Vector3Distance(path[i - 1], path[i]);
      if (segment < 1e-5f) continue;
      while (next <= travelled + segment) {
        g.ball(Vector3Lerp(path[i - 1], path[i], (next - travelled) / segment), radius, {255, 226, 96, 255}, 1.0f, 0.0f);
        next += spacing;
      }
      travelled += segment;
    }
  }

  void drawFlow() {
    flow(wirePath(shapes::kBatteryPlus, pos(model.batteryPlus())), model.batteryCurrent(), -1);
    flow(wirePath(pos(model.batteryMinus()), shapes::kBatteryMinus), model.batteryCurrent(), -2);
    for (const Part& p : model.parts()) {
      const Vector3 a = pos(p.a), b = pos(p.b);
      const auto legs = model.legCurrents(p.id);
      if (p.kind == PartKind::Wire) {
        flow(wirePath(a, b), legs[0], p.id * 4);
      } else if (threeLegged(p.kind)) {
        const Vector3 holes[3] = {a, pos(p.mid), b};
        for (int i = 0; i < 3; ++i) flow({lifted(holes[i], -0.1f), lifted(holes[i], 1.0f)}, legs[i], p.id * 4 + i, 0.55f);
      } else {
        const bool upright = p.kind == PartKind::Capacitor && shapes::radialCapacitor(a, b);
        const float h = upright ? 0.4f : shapes::bodyHeight(p.kind);
        flow({a, lifted(a, h), lifted(b, h), b}, legs[0], p.id * 4);
      }
    }
  }

  // ---- 3D scene ----

  float glow(const Part& p) const {
    return p.burnt ? 0.0f : float(std::clamp(model.current(p.id) / 0.015, 0.0, 1.0));
  }

  void drawScene() {
    shapes::Painter s{g};
    s.board(model);
    s.battery(pos(model.batteryPlus()), pos(model.batteryMinus()));
    for (const Part& p : model.parts()) {
      const Vector3 a = pos(p.a), b = pos(p.b);
      const CatalogEntry* e = model.entryOf(p);
      switch (p.kind) {
        case PartKind::Wire: s.wire(a, b, shapes::wireColor(p.id)); break;
        case PartKind::Resistor: s.resistor(a, b, p.value); break;
        case PartKind::Capacitor: s.capacitor(a, b, p.value); break;
        case PartKind::Switch: s.toggle(a, b, p.closed); break;
        case PartKind::Diode: s.diode(a, b, e->color, p.burnt); break;
        case PartKind::Led: s.ledBase(a, b, e->color, glow(p), p.burnt); break;
        case PartKind::Transistor:
          if (e->device == CatalogEntry::Device::Mosfet) s.powerTransistor(a, pos(p.mid), b);
          else s.transistor(a, pos(p.mid), b);
          break;
        case PartKind::Potentiometer: s.potentiometer(a, pos(p.mid), b, float(p.position)); break;
      }
    }
    if (const Part* p = model.find(selected)) {
      const Color c = {0, 236, 255, 255};
      s.marker(p->a, c);
      s.marker(p->b, c);
      if (threeLegged(p->kind)) s.marker(p->mid, c);
    }

    const Color good = {70, 255, 172, 255}, bad = {255, 86, 100, 255};
    if (tool == Tool::Wire || tool == Tool::Place) {
      const auto hover = holeAt(GetMousePosition());
      if (first) s.marker(*first, good);
      if (hover && !overUi(GetMousePosition())) {
        const bool ok = first ? model.canPlace(placingKind(), *first, *hover) : model.isFree(*hover);
        s.marker(*hover, ok ? good : bad);
        if (first) g.rod(lifted(pos(*first), 0.9f), lifted(pos(*hover), 0.9f), 0.12f, ok ? good : bad, 1.0f, 0.0f);
      }
    }
    if (dragId >= 0 && dragged >= 5.0f) {
      if (const auto to = dragTarget(GetMousePosition())) {
        const Color c = model.canMove(dragId, to->first, to->second) ? good : bad;
        s.marker(to->first, c);
        s.marker(to->second, c);
        g.rod(lifted(pos(to->first), 0.9f), lifted(pos(to->second), 0.9f), 0.12f, c, 1.0f, 0.0f);
      }
    }

    if (showCurrent) drawFlow();

    // See-through LED lenses go after everything solid.
    for (const Part& p : model.parts())
      if (p.kind == PartKind::Led) s.ledLens(pos(p.a), pos(p.b), model.entryOf(p)->color, glow(p), p.burnt);

    // Light spilling from lit LEDs: additive, and not written to the depth buffer.
    BeginBlendMode(BLEND_ADDITIVE);
    rlDisableDepthMask();
    for (const Part& p : model.parts())
      if (p.kind == PartKind::Led) s.ledGlow(pos(p.a), pos(p.b), model.entryOf(p)->color, glow(p));
    rlEnableDepthMask();
    EndBlendMode();
  }

  // Column letters and row numbers, printed on the board like the real thing.
  void drawBoardLabels() const {
    const Camera3D cam = camera();
    const float size = std::clamp(560.0f / distance, 9.0f, 15.0f);
    const Color ink = {122, 114, 98, 255};
    auto at = [&](Vector3 world, const char* s) {
      const Vector2 p = GetWorldToScreen(world, cam);
      g.text(s, p.x - g.width(s, size) / 2, p.y - size / 2, size, ink);
    };
    for (char col = 'a'; col <= 'j'; ++col) {
      const float z = float(BoardModel::z(HoleRef::strip(col, 1)));
      const char label[2] = {col, 0};
      at({0.1f, 0.0f, z}, label);
      at({kRows + 0.9f, 0.0f, z}, label);
    }
    for (int row = 1; row <= kRows; ++row)
      if (row == 1 || row % 5 == 0)
        for (float z : {-6.25f, 6.25f}) at({float(row), 0.0f, z}, TextFormat("%d", row));
  }

  // ---- 2D interface ----

  std::string fit(const std::string& s, float size, float maxWidth) const {
    if (g.width(s.c_str(), size) <= maxWidth) return s;
    std::string out = s;
    while (!out.empty() && g.width((out + g.ellipsis()).c_str(), size) > maxWidth) out.pop_back();
    return out + g.ellipsis();
  }

  void button(Rectangle r, const char* label, bool active, float size = 13, Color tone = kCyan) const {
    const bool over = hot(r);
    cutFill(r, 7, active ? tone : Fade(tone, over ? 0.20f : 0.07f));
    if (active || over) neon(r, 7, tone);
    else cutStroke(r, 7, Fade(tone, 0.5f));
    g.text(label, r.x + (r.width - g.width(label, size)) / 2, r.y + (r.height - size) / 2, size, active ? kInk : over ? WHITE : kText, active);
  }

  // A glass panel with a title strip.
  void panel(Rectangle r, const char* title, const char* right = nullptr) const {
    cutFill(r, 14, kGlass);
    scanlines(r);
    cutFill({r.x, r.y, r.width, 30}, 14, Fade(kCyan, 0.10f));
    neon(r, 14, Fade(kCyan, 0.85f));
    DrawRectangleRec({r.x + 14, r.y + 30, r.width - 14, 1}, Fade(kCyan, 0.45f));
    g.text(title, r.x + 20, r.y + 9, 12, kCyan, true);
    if (right) g.text(right, r.x + r.width - 12 - g.width(right, 11), r.y + 10, 11, kDim);
    // Corner ticks.
    DrawRectangleRec({r.x + r.width - 26, r.y + r.height - 3, 12, 2}, kCyan);
    DrawRectangleRec({r.x + 4, r.y + r.height - 14, 2, 10}, kCyan);
  }

  // A small schematic symbol for a catalog row.
  void icon(const CatalogEntry& e, Rectangle box) const {
    cutFill(box, 5, {0, 30, 44, 200});
    cutStroke(box, 5, Fade(kCyan, 0.35f), 1.0f);
    const float cx = box.x + box.width / 2, cy = box.y + box.height / 2;
    Color c = kText;
    auto line = [&](float x0, float y0, float x1, float y1) { DrawLineEx({cx + x0, cy + y0}, {cx + x1, cy + y1}, 1.6f, c); };
    auto zigzag = [&]() {
      line(-13, 0, -9, 0);
      for (int i = 0; i < 6; ++i) line(-9 + 3 * i, i % 2 ? 4.0f : -4.0f, -6 + 3 * i, i % 2 ? -4.0f : 4.0f);
      line(9, 0, 13, 0);
      line(-9, 0, -9, -4);
      line(9, 0, 9, 4);
    };
    switch (e.kind) {
      case PartKind::Resistor:
        c = {255, 214, 150, 255};
        zigzag();
        break;
      case PartKind::Potentiometer:
        c = {120, 190, 255, 255};
        zigzag();
        line(0, -11, 0, -5);
        line(0, -5, -3, -8);
        line(0, -5, 3, -8);
        break;
      case PartKind::Capacitor:
        c = {130, 170, 255, 255};
        line(-13, 0, -3, 0);
        line(3, 0, 13, 0);
        line(-3, -8, -3, 8);
        line(3, -8, 3, 8);
        break;
      case PartKind::Switch:
        line(-13, 0, -6, 0);
        line(-6, 0, 6, -7);
        line(6, 0, 13, 0);
        DrawCircleV({cx - 6, cy}, 2.0f, c);
        DrawCircleV({cx + 6, cy}, 2.0f, c);
        break;
      case PartKind::Diode:
      case PartKind::Led: {
        if (e.kind == PartKind::Led) c = rgb(e.color, 1.0f);
        else if (e.category == "Zener diodes") c = {255, 170, 110, 255};
        else if (e.category == "Schottky diodes") c = {150, 220, 255, 255};
        line(-13, 0, -5, 0);
        line(5, 0, 13, 0);
        line(-5, -6, -5, 6);
        line(-5, -6, 5, 0);
        line(-5, 6, 5, 0);
        line(5, -6, 5, 6);
        if (e.kind == PartKind::Led) {
          line(1, -8, 5, -12);
          line(6, -6, 10, -10);
        } else if (e.category == "Zener diodes") {
          line(5, -6, 8, -8);
          line(5, 6, 2, 8);
        }
        break;
      }
      case PartKind::Transistor: {
        if (e.device == CatalogEntry::Device::Bjt) {
          c = e.bjt.pnp ? Color{230, 150, 255, 255} : Color{110, 255, 180, 255};
          DrawCircleLinesV({cx + 1, cy}, 11.0f, Fade(c, 0.7f));
          line(-13, 0, -3, 0);
          line(-3, -6, -3, 6);
          line(-3, -3, 6, -9);
          line(-3, 3, 6, 9);
          if (e.bjt.pnp) {
            line(0, 5, 0.5f, 1.5f);  // arrow into the base
            line(0, 5, 3.5f, 4.5f);
          } else {
            line(6, 9, 1.5f, 8.5f);  // arrow out of the emitter
            line(6, 9, 5, 4.5f);
          }
        } else {
          c = e.fet.pChannel ? Color{255, 150, 190, 255} : Color{255, 222, 110, 255};
          const bool mos = e.device == CatalogEntry::Device::Mosfet;
          line(-13, 0, mos ? -6.0f : -2.0f, 0);          // gate
          if (mos) line(-6, -6, -6, 6);                  // insulated gate plate
          line(-2, -8, -2, 8);                           // channel
          line(-2, -5, 8, -5);
          line(8, -5, 8, -12);                           // drain
          line(-2, 5, 8, 5);
          line(8, 5, 8, 12);                             // source
          const float tip = e.fet.pChannel ? -9.0f : (mos ? -2.0f : -3.0f), tail = e.fet.pChannel ? -5.0f : -6.0f;
          if (!mos) {
            line(tip, 0, tail - (e.fet.pChannel ? -1.0f : 1.0f), -3);  // arrow on the gate
            line(tip, 0, tail - (e.fet.pChannel ? -1.0f : 1.0f), 3);
          }
        }
        break;
      }
      case PartKind::Wire: break;
    }
  }

  void drawTopBar() const {
    DrawRectangle(0, 0, GetScreenWidth(), int(kTop), {4, 9, 15, 240});
    scanlines({0, 0, W(), kTop});
    DrawRectangleRec({0, kTop - 1, W(), 1}, kCyan);
    DrawRectangleRec({0, kTop, W(), 3}, Fade(kCyan, 0.16f));
    // Mark: a diamond with a lit core.
    const Vector2 m = {26, 27};
    tri({m.x, m.y - 12}, {m.x + 12, m.y}, {m.x, m.y + 12}, Fade(kCyan, 0.25f));
    tri({m.x, m.y - 12}, {m.x - 12, m.y}, {m.x, m.y + 12}, Fade(kCyan, 0.25f));
    DrawLineEx({m.x, m.y - 12}, {m.x + 12, m.y}, 1.4f, kCyan);
    DrawLineEx({m.x + 12, m.y}, {m.x, m.y + 12}, 1.4f, kCyan);
    DrawLineEx({m.x, m.y + 12}, {m.x - 12, m.y}, 1.4f, kCyan);
    DrawLineEx({m.x - 12, m.y}, {m.x, m.y - 12}, 1.4f, kCyan);
    DrawCircleV(m, 3.0f + 1.0f * float(std::sin(GetTime() * 3.0)), kCyan);
    g.text("BREADSIM", 48, 9, 22, kText, true);
    g.text("LAB CONSOLE // BENCH 01", 49, 33, 10, kDim);
    for (const TopButton& b : topButtons()) {
      const bool active = (b.action == ToolSelect && tool == Tool::Select) || (b.action == ToolWire && tool == Tool::Wire) ||
                          (b.action == ToolErase && tool == Tool::Erase) || (b.action == Flow && showCurrent);
      button(b.r, b.label, active, 13, b.action == Flow ? kAmber : kCyan);
    }
  }

  void drawSidebar() {
    const Rectangle side = sidebar();
    const Filtered& f = visible();
    panel(side, "COMPONENT DATABASE", TextFormat("%d / %d", int(f.rows.size()), int(f.catalogSize)));

    const Rectangle sb = searchBox();
    cutFill(sb, 6, {0, 26, 38, 220});
    if (searchFocus) neon(sb, 6, kCyan);
    else cutStroke(sb, 6, Fade(kCyan, 0.45f));
    g.text(">", sb.x + 10, sb.y + 8, 14, kCyan, true);
    if (query.empty() && !searchFocus) {
      g.text("search parts   [ / ]", sb.x + 28, sb.y + 9, 12, kFaint);
    } else {
      g.text(query.c_str(), sb.x + 28, sb.y + 8, 14, kText);
      if (searchFocus && std::fmod(GetTime(), 1.0) < 0.55)
        DrawRectangleRec({sb.x + 29 + g.width(query.c_str(), 14), sb.y + 8, 8, 15}, kCyan);
    }

    const std::vector<Chip> cs = chips(f.categories);
    for (const Chip& c : cs) {
      const bool on = c.category == category;
      cutFill(c.r, 5, on ? kCyan : Fade(kCyan, hot(c.r) ? 0.22f : 0.08f));
      cutStroke(c.r, 5, on ? kCyan : Fade(kCyan, 0.4f), 1.0f);
      g.text(upper(chipLabel(c.category)).c_str(), c.r.x + 9, c.r.y + 6, 11, on ? kInk : kDim, on);
    }

    const Rectangle area = listArea(cs);
    BeginScissorMode(int(area.x), int(area.y), int(area.width), int(area.height));
    const int firstRow = std::max(0, int(catalogScroll / kRowH));
    const int lastRow = std::min(int(f.rows.size()), firstRow + int(area.height / kRowH) + 2);
    for (int i = firstRow; i < lastRow; ++i) {
      const CatalogEntry& e = model.catalog().entries()[f.rows[i]];
      const Rectangle r = rowRect(area, i);
      const bool on = tool == Tool::Place && placing == e.name;
      if (on) {
        cutFill(r, 7, Fade(kCyan, 0.16f));
        neon(r, 7, kCyan);
      } else if (hot(r) && hot(area)) {
        cutFill(r, 7, Fade(kCyan, 0.08f));
        cutStroke(r, 7, Fade(kCyan, 0.35f), 1.0f);
      }
      icon(e, {r.x + 7, r.y + 5, 30, 30});
      g.text(fit(e.label, 14, r.width - 56).c_str(), r.x + 46, r.y + 5, 14, on ? WHITE : kText, true);
      g.text(fit(e.description, 11, r.width - 56).c_str(), r.x + 46, r.y + 23, 11, kDim);
    }
    if (f.rows.empty()) g.text("NO MATCH", area.x + 10, area.y + 10, 13, kAmber, true);
    EndScissorMode();

    // Scroll thumb.
    const float content = kRowH * float(f.rows.size());
    if (content > area.height) {
      const float h = std::max(28.0f, area.height * area.height / content);
      const float y = area.y + (area.height - h) * catalogScroll / (content - area.height);
      DrawRectangleRec({area.x + area.width - 4, area.y, 2, area.height}, Fade(kCyan, 0.12f));
      DrawRectangleRec({area.x + area.width - 5, y, 4, h}, kCyan);
    }
  }

  // The selected part's voltage and current over the last few seconds.
  void drawScope(Rectangle r) const {
    DrawRectangleRec(r, {0, 20, 30, 220});
    for (int i = 1; i < 6; ++i) DrawRectangleRec({r.x + r.width * i / 6.0f, r.y, 1, r.height}, Fade(kCyan, 0.10f));
    for (int i = 1; i < 4; ++i) DrawRectangleRec({r.x, r.y + r.height * i / 4.0f, r.width, 1}, Fade(kCyan, 0.10f));
    DrawRectangleLinesEx(r, 1.0f, Fade(kCyan, 0.5f));
    auto trace = [&](const std::vector<float>& data, Color c, const char* unit, float labelX) {
      if (data.size() < 2) return;
      float peak = 1e-9f;
      for (float v : data) peak = std::max(peak, std::fabs(v));
      const float mid = r.y + r.height / 2, scale = (r.height / 2 - 6) / peak;
      for (size_t i = 1; i < data.size(); ++i) {
        const float x0 = r.x + r.width * float(i - 1) / float(kHistory - 1), x1 = r.x + r.width * float(i) / float(kHistory - 1);
        DrawLineEx({x0, mid - data[i - 1] * scale}, {x1, mid - data[i] * scale}, 1.5f, c);
      }
      g.text(TextFormat("\xC2\xB1%.3g %s", peak, unit), labelX, r.y + 3, 10, c);
    };
    trace(historyV, kCyan, "V", r.x + 5);
    trace(historyI, kAmber, "mA", r.x + r.width / 2 + 5);
  }

  void drawInspector() const {
    const Inspector in = inspector();
    const Part* p = model.find(selected);
    if (!p) return;
    const CatalogEntry* e = model.entryOf(*p);
    panel(in.box, "TELEMETRY", TextFormat("ID %03d", p->id));
    const float x = in.box.x + 14, inner = in.box.width - 28;
    g.text(fit(e ? e->label : "Wire", 18, inner).c_str(), x, in.box.y + 40, 18, WHITE, true);
    g.text(fit(e ? e->description : "jumper wire", 11, inner).c_str(), x, in.box.y + 64, 11, kDim);

    float y = in.box.y + 90;
    for (const auto& [key, value] : in.readings) {
      DrawRectangleRec({x, y + 20, inner, 1}, Fade(kCyan, 0.14f));
      g.text(upper(key).c_str(), x, y + 4, 11, kDim);
      g.text(value.c_str(), x + inner - g.width(value.c_str(), 15), y + 1, 15, kCyan, true);
      y += 24;
    }
    drawScope(in.scope);
    if (in.hasValue) {
      button(in.minus, "-", false, 18);
      button(in.plus, "+", false, 18);
      const std::string v = formatValue(*p);
      g.text(v.c_str(), in.box.x + (in.box.width - g.width(v.c_str(), 16)) / 2, in.minus.y + 7, 16, WHITE, true);
    }
    if (in.hasSlider) {
      const float cy = in.slider.y + in.slider.height / 2, at = in.slider.x + in.slider.width * float(p->position);
      DrawRectangleRec({in.slider.x, cy - 2, in.slider.width, 4}, Fade(kCyan, 0.2f));
      DrawRectangleRec({in.slider.x, cy - 2, at - in.slider.x, 4}, kCyan);
      tri({at, cy - 9}, {at + 7, cy}, {at, cy + 9}, WHITE);
      tri({at, cy - 9}, {at - 7, cy}, {at, cy + 9}, WHITE);
    }
    if (in.hasToggle) button(in.toggle, p->closed ? "OPEN THE SWITCH" : "CLOSE THE SWITCH", false, 13, kGreen);
    button(in.remove, "REMOVE", false, 13, kRed);
  }

  const char* hint() const {
    if (searchFocus) return "Type to filter the database.  Enter keeps the filter, Esc clears it.";
    if (tool == Tool::Select)
      return "Click a part for telemetry.  Drag it to move it, or drag one end to move that leg.  Drag empty space to turn the view, scroll to zoom.";
    if (tool == Tool::Erase) return "Click a part to remove it.  Esc goes back to Select.";
    if (first) return "Click the hole for the other end.  Green means it fits.  Right-click cancels.";
    switch (placingKind()) {
      case PartKind::Led:
      case PartKind::Diode: return "Click the hole for the + leg (anode), then the hole for the - leg.";
      case PartKind::Transistor: return "Click the hole for the first leg, then the hole two further along for the third.  Leg order is in the part's description.";
      case PartKind::Potentiometer: return "Click the hole for one end, then the hole two further along.  The middle leg is the wiper.";
      default: return "Click the hole for the first leg.";
    }
  }

  void drawStatus() const {
    const float y = H() - kStatusH;
    DrawRectangle(0, int(y), GetScreenWidth(), int(kStatusH), {4, 9, 15, 240});
    scanlines({0, y, W(), kStatusH});
    DrawRectangleRec({0, y, W(), 1}, Fade(kCyan, 0.7f));
    // Battery load meter: 10 uA at the left to 10 A at the right, on a log scale.
    const double amps = std::fabs(model.batteryCurrent());
    const float level = float(std::clamp((std::log10(std::max(amps, 1e-5)) + 5.0) / 6.0, 0.0, 1.0));
    const char* stats = TextFormat("PARTS %d   T+%.1fs   %d FPS", int(model.parts().size()), model.time(), GetFPS());
    const float statsW = g.width(stats, 12);
    float x = W() - 14 - statsW;
    g.text(stats, x, y + 9, 12, kDim);
    x -= 150;
    const Color tone = amps > 1.0 ? kRed : amps > 0.1 ? kAmber : kGreen;
    for (int i = 0; i < 20; ++i)
      DrawRectangleRec({x + 6.0f * i, y + 10, 4, 10}, i < int(level * 20.0f + 0.5f) ? tone : Fade(kCyan, 0.15f));
    const std::string load = "BAT " + formatAmps(model.batteryCurrent());
    x -= g.width(load.c_str(), 12) + 12;
    g.text(load.c_str(), x, y + 9, 12, tone, true);
    g.text(">", 14, y + 8, 13, kCyan, true);
    g.text(fit(hint(), 12, x - 60).c_str(), 30, y + 9, 12, kDim);
  }

  void drawNotices() const {
    float y = kTop + 16;
    const float room = W() - kSideW - 3 * kPad - (model.find(selected) ? kInspW + kPad : 0.0f);
    auto banner = [&](const std::string& full, Color c) {
      const std::string s = fit(upper(full), 13, room - 60);
      const float w = g.width(s.c_str(), 13) + 46, x = kSideW + 2 * kPad + (room - w) / 2;
      const Rectangle r = {x, y, w, 30};
      cutFill(r, 8, {4, 10, 16, 236});
      neon(r, 8, c);
      if (std::fmod(GetTime(), 0.9) < 0.6) DrawRectangleRec({x + 14, y + 10, 10, 10}, c);
      g.text(s.c_str(), x + 32, y + 9, 13, kText, true);
      y += 38;
    };
    if (model.batteryCurrent() > 1.0) banner(TextFormat("Short circuit: battery pushing %.1f A", model.batteryCurrent()), kRed);
    const auto burnt = std::count_if(model.parts().begin(), model.parts().end(), [](const Part& p) { return p.burnt; });
    if (burnt > 0) banner("A part burnt out: too much current. Remove it and add a resistor.", kAmber);
    if (model.failedSteps() > 0) banner(TextFormat("%d solver steps failed", model.failedSteps()), kAmber);
    if (GetTime() < toastUntil) banner(toast, toastColor);
  }

  // A small tag by the cursor: the hole you are over, or the part.
  void drawCursorTag() const {
    const Vector2 mouse = GetMousePosition();
    if (overUi(mouse) || dragId >= 0) return;
    std::string tag;
    if (tool == Tool::Wire || tool == Tool::Place) {
      if (const auto h = holeAt(mouse)) tag = upper(holeToText(*h)) + (model.isFree(*h) ? "" : "  TAKEN");
    } else if (const Part* p = model.find(partAt(mouse))) {
      const CatalogEntry* e = model.entryOf(*p);
      tag = upper(e ? e->label : "Wire");
    }
    if (tag.empty()) return;
    const float w = g.width(tag.c_str(), 12) + 16;
    const Rectangle r = {mouse.x + 16, mouse.y + 14, w, 22};
    cutFill(r, 5, {4, 10, 16, 230});
    cutStroke(r, 5, kCyan, 1.0f);
    g.text(tag.c_str(), r.x + 8, r.y + 5, 12, kText, true);
  }

  // Darkened screen edges.
  void drawVignette() const {
    const int w = GetScreenWidth(), h = GetScreenHeight();
    const Color edge = {0, 4, 8, 150}, none = {0, 4, 8, 0};
    DrawRectangleGradientV(0, int(kTop), w, 110, edge, none);
    DrawRectangleGradientV(0, h - 140, w, 140, none, edge);
    DrawRectangleGradientH(0, 0, 150, h, edge, none);
    DrawRectangleGradientH(w - 150, 0, 150, h, none, edge);
  }

  // Keeps the scope's history for the selected part.
  static constexpr int kHistory = 180;
  std::vector<float> historyV, historyI;
  int historyOf = -1;
  void sampleScope() {
    if (historyOf != selected) {
      historyOf = selected;
      historyV.clear();
      historyI.clear();
    }
    if (!model.find(selected)) return;
    historyV.push_back(float(model.voltage(selected)));
    historyI.push_back(float(model.current(selected) * 1e3));
    if (int(historyV.size()) > kHistory) {
      historyV.erase(historyV.begin());
      historyI.erase(historyI.begin());
    }
  }

  // `capture` saves the finished frame as an image (used by --screenshot).
  void frame(const char* capture = nullptr) {
    input();
    frameSeconds = fixedStep ? 1.0f / 60.0f : std::min(GetFrameTime(), 0.1f);
    stepsLastFrame = std::clamp(int(std::lround(frameSeconds / kDt)), 1, kMaxStepsPerFrame);
    model.advance(kDt, stepsLastFrame);

    sampleScope();

    BeginDrawing();
    ClearBackground({3, 6, 10, 255});
    DrawRectangleGradientV(0, 0, GetScreenWidth(), GetScreenHeight(), {10, 26, 42, 255}, {2, 5, 9, 255});
    const Camera3D cam = camera();
    BeginMode3D(cam);
    g.begin(cam);
    drawScene();
    EndMode3D();
    drawBoardLabels();
    drawVignette();
    drawSidebar();
    drawInspector();
    drawTopBar();
    drawStatus();
    drawNotices();
    drawCursorTag();
    if (capture) {
      rlDrawRenderBatchActive();  // flush the pending 2D drawing first
      const Image shot = LoadImageFromScreen();
      ExportImage(shot, capture);
      UnloadImage(shot);
    }
    EndDrawing();
  }

  // ---- scripted checks, driven through the same code as real clicks ----

  Vector2 onScreen(const HoleRef& h) const { return GetWorldToScreen(pos(h), camera()); }

  // Every hole not hidden behind a panel must be found again from where it appears on screen.
  int holesNotPickable() const {
    int bad = 0;
    auto check = [&](const HoleRef& h) {
      if (!model.exists(h)) return;
      const auto found = holeAt(onScreen(h));
      if (!found || !(*found == h)) ++bad;
    };
    for (int row = 1; row <= kRows; ++row) {
      for (char col = 'a'; col <= 'j'; ++col) check(HoleRef::strip(col, row));
      for (Rail r : {Rail::TopPlus, Rail::TopMinus, Rail::BottomPlus, Rail::BottomMinus}) check(HoleRef::power(r, row));
    }
    return bad;
  }

  // Edits the switch example through simulated typing, clicks and drags: finds
  // parts by searching the catalog, builds a transistor stage with a Zener
  // from the library, moves things around, then saves and reloads.
  void scriptedBuild() {
    const auto H = HoleRef::strip;
    const auto P = HoleRef::power;
    loadExample(1);
    int missing = 0;
    auto place = [&](const char* entry, const HoleRef& a, const HoleRef& b) {
      if (entry) {
        // Type the name into the search box and click its row.
        query = entry;
        category = "All";
        const Filtered& f = visible();
        const Rectangle area = listArea(chips(f.categories));
        bool found = false;
        for (int i = 0; i < int(f.rows.size()) && !found; ++i)
          if (model.catalog().entries()[f.rows[i]].name == entry) {
            const Rectangle r = rowRect(area, i);
            clickUi({r.x + 60, r.y + 10});
            found = true;
          }
        missing += !found;
        query.clear();
      } else {
        act(ToolWire);
      }
      clickScene(onScreen(a));
      clickScene(onScreen(b));
      return selected;
    };
    const size_t before = model.parts().size();
    // A potentiometer across the supply sets the base current of a 2N2222 driving a green LED.
    place(nullptr, P(Rail::TopPlus, 20), H('a', 20));
    const int pot = place("Potentiometer", H('c', 20), H('c', 22));
    place(nullptr, H('a', 22), H('h', 22));
    place(nullptr, H('j', 22), P(Rail::BottomMinus, 22));
    const int rb = place("Resistor", H('b', 21), H('b', 26));
    const int q = place("2N2222", H('d', 25), H('d', 27));     // E 25, B 26, C 27
    place(nullptr, H('a', 25), H('g', 25));
    place(nullptr, H('i', 25), P(Rail::BottomMinus, 25));
    const int led = place("LED_GREEN", H('c', 28), H('c', 27));
    const int rc = place("Resistor", P(Rail::TopPlus, 28), H('a', 28));
    // From the downloaded library: a 5.1 V Zener fed through a resistor, and an upright capacitor across it.
    place("Resistor", P(Rail::TopPlus, 15), H('a', 15));
    const int zener = place("1N4733A", H('c', 18), H('c', 15));  // cathode on the resistor's strip
    place(nullptr, H('a', 18), P(Rail::BottomMinus, 17));
    const int cap = place("Capacitor", H('e', 15), H('e', 18));
    place("IRF510", H('h', 4), H('h', 6));                      // a power MOSFET from the library, just to look at
    place("LED_RED", H('d', 25), H('c', 24));                   // d25 is taken: must do nothing
    const size_t placed = model.parts().size() - before;

    act(ToolSelect);
    selected = pot;
    for (int i = 0; i < 6; ++i) nudge(-1);                      // turn the knob toward the supply end
    selected = rb;
    for (int i = 0; i < 8; ++i) stepValue(+1);                  // 470 -> 2.2 k

    // A screen position where a press is certain to take hold of this part
    // (and, if asked, of its b leg) rather than of something in front of it.
    auto grabPoint = [&](int id, bool legB) -> std::optional<Vector2> {
      for (const Vector3& point : outline(*model.find(id))) {
        const Vector2 screen = GetWorldToScreen(point, camera());
        const Hit hit = hitAt(screen);
        if (hit.id == id && (!legB || hit.t > 0.8f) && !overUi(screen)) return screen;
      }
      return std::nullopt;
    };
    const Part* r = model.find(rc);
    bool legMoved = false, refused = false, bodyMoved = false;
    if (const auto grab = grabPoint(rc, true)) {
      beginDrag(*grab);
      endDrag(onScreen(H('b', 28)));
      legMoved = r->b == H('b', 28);
    }
    if (const auto grab = grabPoint(rc, true)) {
      beginDrag(*grab);
      endDrag(onScreen(H('c', 28)));
      refused = r->b == H('b', 28);
    }
    const Part* t = model.find(q);
    if (const auto grab = grabPoint(q, false)) {
      beginDrag(*grab);
      endDrag(Vector2Add(*grab, Vector2Subtract(onScreen(H('e', 26)), onScreen(H('d', 26)))));
      bodyMoved = t->a == H('e', 25) && t->mid == H('e', 26) && t->b == H('e', 27);
    }

    // Category chips and search narrow the list.
    category = "NPN transistors";
    const size_t npn = visible().rows.size();
    category = "All";
    query = "zener";
    const size_t zenerHits = visible().rows.size();
    query.clear();

    // Save, wreck the board, load it back.
    const std::string saved = saveBoard(model);
    saveSlot();
    model.clear();
    const bool reloaded = loadSlot() && saveBoard(model) == saved;
    scriptedLed = scriptedQ = scriptedZener = -1;
    for (const Part& p : model.parts()) {  // ids are new after a load
      if (p.model == "LED_GREEN") scriptedLed = p.id;
      if (p.model == "2N2222") scriptedQ = p.id;
      if (p.model == "1N4733A") scriptedZener = p.id;
    }
    (void)led;
    (void)zener;
    (void)cap;
    if (scriptedQ >= 0)
      if (const auto grab = grabPoint(scriptedQ, false)) clickScene(*grab);  // select the transistor: opens the inspector

    std::printf("scripted: catalog %zu parts (%zu NPN, %zu match \"zener\"), %d not found by search, placed %zu of 15\n",
                model.catalog().entries().size(), npn, zenerHits, missing, placed);
    std::printf("scripted: holes not pickable=%d, leg moved=%d, occupied refused=%d, transistor moved=%d, "
                "save+load identical=%d, transistor selected=%d\n",
                holesNotPickable(), legMoved, refused, bodyMoved, reloaded, selected == scriptedQ);
  }
  int scriptedLed = -1, scriptedQ = -1, scriptedZener = -1;
};

App* app = nullptr;

}  // namespace

// Usage: breadsim [file ...] [--screenshot out.png [blinker|switch|build] [frames]]
// Files can be saved boards (.bsim) or component libraries (SPICE .lib or Qucs .lib),
// the same as dropping them on the window.
// --screenshot renders off-screen, saves one frame and exits; "build" edits the board through scripted input.
int main(int argc, char** argv) {
  [[maybe_unused]] const char* capture = nullptr;
  [[maybe_unused]] const char* scenario = "blinker";
  [[maybe_unused]] int frames = 40;
  std::vector<const char*> files;
  for (int i = 1; i < argc; ++i) {
    if (TextIsEqual(argv[i], "--screenshot") && i + 1 < argc) {
      capture = argv[++i];
      if (i + 1 < argc && argv[i + 1][0] != '-') scenario = argv[++i];
      if (i + 1 < argc && argv[i + 1][0] != '-') frames = TextToInteger(argv[++i]);
    } else if (argv[i][0] != '-') {
      files.push_back(argv[i]);
    }
  }

  int width = 1360, height = 800;
#ifdef __EMSCRIPTEN__
  width = EM_ASM_INT({ return window.innerWidth; });
  height = EM_ASM_INT({ return window.innerHeight; });
#endif
  unsigned flags = FLAG_MSAA_4X_HINT | FLAG_WINDOW_RESIZABLE;
#ifndef __EMSCRIPTEN__
  flags |= FLAG_WINDOW_HIGHDPI | (capture ? FLAG_WINDOW_HIDDEN : 0);
#endif
  SetConfigFlags(flags);
#ifdef __EMSCRIPTEN__
  // raylib does not survive a missing GL context on the web, so test first.
  const bool hasGl = EM_ASM_INT({ return document.createElement('canvas').getContext('webgl') ? 1 : 0; });
  if (!hasGl) {
    EM_ASM({
      document.body.innerHTML =
          '<p style="color:#e1e4eb;font:16px sans-serif;padding:24px">breadsim needs WebGL, ' +
          'which this browser has switched off or does not support.</p>';
    });
    return 1;
  }
#endif
  SetTraceLogLevel(LOG_WARNING);
  InitWindow(width, height, "breadsim");
  if (!IsWindowReady()) return 1;
  SetExitKey(KEY_NULL);  // Esc cancels a tool; it must not quit
  SetWindowMinSize(980, 620);

  static App instance;
  app = &instance;
#ifdef __EMSCRIPTEN__
  const std::string assets = "assets";
#else
  const std::string assets = std::string(GetApplicationDirectory()) + "assets";
#endif
  instance.g.load((assets + "/DejaVuSansMono.ttf").c_str(), (assets + "/DejaVuSansMono-Bold.ttf").c_str());
  const int library = instance.loadLibraries((assets + "/library").c_str());
  instance.loadExample(0);
  if (library > 0) instance.say(TextFormat("%d components in the catalog", int(instance.model.catalog().entries().size())));

#ifdef __EMSCRIPTEN__
  instance.loadSlot(true);  // pick up where the last visit left off
  emscripten_set_main_loop([] { app->frame(); }, 0, 1);
#else
  if (!capture) instance.loadSlot(true);
  for (const char* file : files) instance.openFile(file);
  if (capture) {
    instance.fixedStep = true;
    instance.slotPath = std::string(capture) + ".bsim";  // keep test saves out of the real slot
    if (TextIsEqual(scenario, "switch")) instance.loadExample(1);
    if (TextIsEqual(scenario, "build")) instance.scriptedBuild();
    for (int i = 0; i < frames; ++i) app->frame();
    app->frame(capture);
    if (instance.scriptedLed >= 0)
      std::printf("scripted circuit after reload: LED %s, transistor Ic %s, Zener holds %.2f V\n",
                  formatAmps(instance.model.current(instance.scriptedLed)).c_str(),
                  formatAmps(instance.model.current(instance.scriptedQ)).c_str(),
                  -instance.model.voltage(instance.scriptedZener));
    CloseWindow();
    return 0;
  }
  SetTargetFPS(60);
  while (!WindowShouldClose()) app->frame();
#endif
  CloseWindow();
  return 0;
}
