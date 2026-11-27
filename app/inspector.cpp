#include "inspector.hpp"

#include <algorithm>
#include <cmath>

#include "format.hpp"
#include "shapes.hpp"
#include "style.hpp"

using namespace bsim;
using namespace ui;

namespace {
constexpr float kPad = 10.0f, kLine = 18.0f, kHeader = 50.0f;  // compact, as CAD property panels are

bool hasValue(const Part& p) {
  return p.kind == PartKind::Resistor || p.kind == PartKind::Capacitor || p.kind == PartKind::Potentiometer;
}
}  // namespace

void Inspector::sample() {
  if (historyOf_ != editor_.selected) {
    historyOf_ = editor_.selected;
    historyV_.clear();
    historyI_.clear();
  }
  if (!editor_.selectedPart()) return;
  historyV_.push_back(float(model_.voltage(editor_.selected)));
  historyI_.push_back(float(model_.current(editor_.selected) * 1e3));
  if (int(historyV_.size()) > kHistory) {
    historyV_.erase(historyV_.begin());
    historyI_.erase(historyI_.begin());
  }
}

// ---- what is on the panel ---------------------------------------------------

void Inspector::selectionWidgets(const Part& p, std::vector<Widget>& out, float& y) const {
  using K = Widget::Kind;
  using A = Action;
  const Rectangle panel = rightPanel();
  const float x = panel.x + kPad, w = panel.width - 2 * kPad;
  const CatalogEntry* e = model_.entryOf(p);
  auto heading = [&](const char* text) {
    y += 6;
    out.push_back({K::Heading, {x, y, w, 14}, text});
    y += 18;
  };
  auto button = [&](const char* label, A action, float bx, float bw) { out.push_back({K::Button, {bx, y, bw, 22}, label, "", action}); };

  // ---- properties: whatever about this part can be changed ----
  heading("PROPERTIES");
  const float before = y;
  if (hasValue(p)) {
    const std::string value = editor_.typing ? *editor_.typing + "_" : format::value(g_, p);
    out.push_back({K::Stepper, {x, y, w, 24}, p.kind == PartKind::Capacitor ? "Capacitance" : "Resistance", value});
    y += 28;
    if (editor_.typing) {
      const bool bad = !editor_.typing->empty() && !editor_.typedValue();
      out.push_back({K::Text, {x, y, w, 16}, bad ? "Not a value.  Try 4k7, 100n or 22 uF" : "Enter sets it, Esc cancels"});
      y += kLine;
    }
  }
  if (e && e->hasPosition()) {
    const std::string reading = p.kind == PartKind::Sensor && e ? e->sensorReading(p.position)
                                                                : std::string(TextFormat("%d %%", int(std::lround(p.position * 100))));
    out.push_back({K::Slider, {x, y, w, 34}, p.kind == PartKind::Sensor ? "Surroundings" : "Knob", reading, A::Position});
    y += 38;
  }
  if (p.kind == PartKind::Wire) {
    out.push_back({K::Swatches, {x, y, w, 18}, "Colour", "", A::Colour});
    y += 24;
  }
  if (e && e->hasContact()) {
    if (p.kind != PartKind::Switch) {
      button(p.closed ? "Release its button" : "Press its button", A::Toggle, x, w);
      y += 32;
    } else if (e->momentary) {
      out.push_back({K::Text, {x, y, w, 16}, "Hold it with the mouse, or with Space"});
      y += kLine;
    } else {
      button(e->isModule() || e->legs > 0 ? (p.closed ? "Switch it off   (Space)" : "Switch it on   (Space)")
                                          : (p.closed ? "Open the switch   (Space)" : "Close the switch   (Space)"),
             A::Toggle, x, w);
      y += 32;
    }
  }
  if (p.kind == PartKind::Transistor) {
    button("Swap legs   (R)", A::SwapLegs, x, w);
    y += 32;
  }
  if (p.kind == PartKind::Chip && e && e->chip == ChipType::Microcontroller) {
    button("Edit program   (E)", A::Program, x, w);
    y += 32;
  }
  if (y == before) {
    out.push_back({K::Text, {x, y, w, 16}, "Nothing to set on this part"});
    y += kLine;
  }

  // ---- readings: what it is doing right now ----
  heading("READINGS");
  const bool module = e && (e->isModule() || e->legs > 0);
  const bool pins = p.kind == PartKind::Chip && !module;  // two rows of legs, shown as a table
  for (const auto& [name, value] : hud_.readingsOf(p)) {
    Widget row{K::Row, {x, y, w, 16}, name, value};
    row.wide = pins && name != "Now";
    out.push_back(row);
    y += pins || module ? 15.0f : kLine;
  }
  if (!pins && !module) {
    y += 4;
    out.push_back({K::Trace, {x, y, w, 44}});
    y += 48;
    out.push_back({K::Text, {x, y, w, 14}, "blue: voltage    yellow: current"});
    y += kLine;
  }

  // ---- what can be done to it ----
  y += 6;
  const bool canFlip = p.pins.size() == 2 && p.kind != PartKind::Wire;
  const float third = (w - 12) / 3;
  if (canFlip) button("Flip", A::Flip, x, third);
  button("Copy", A::Duplicate, canFlip ? x + third + 6 : x, canFlip ? third : (w - 6) / 2);
  button("Delete", A::Remove, canFlip ? x + 2 * third + 12 : x + (w - 6) / 2 + 6, canFlip ? third : (w - 6) / 2);
  y += 26;
}

std::vector<Inspector::Widget> Inspector::layout() const {
  using K = Widget::Kind;
  std::vector<Widget> out;
  const Rectangle panel = rightPanel();
  const float x = panel.x + kPad, w = panel.width - 2 * kPad;
  float y = panel.y + kHeader - 4;  // under the title block, which draw() does itself
  if (const Part* p = editor_.selectedPart()) {
    selectionWidgets(*p, out, y);
    return out;
  }
  auto text = [&](const std::string& s) {
    out.push_back({K::Text, {x, y, w, 14}, s});
    y += kLine;
  };
  auto row = [&](const std::string& name, const std::string& value) {
    out.push_back({K::Row, {x, y, w, 16}, name, value});
    y += kLine;
  };
  auto heading = [&](const char* name) {
    y += 6;
    out.push_back({K::Heading, {x, y, w, 14}, name});
    y += 18;
  };
  if (editor_.placingSomething()) {
    heading("PLACING");
    text("Click a hole for each end; green fits.");
    text("Right-click or Esc puts it down.");
    return out;
  }
  heading("BENCH");
  row("Parts", TextFormat("%d", int(model_.parts().size())));
  row("Supply", "9 V battery");
  row("Battery current", format::amps(model_.batteryCurrent()));
  row("Simulated time", TextFormat("%.2f s", model_.time()));
  heading("TIPS");
  text("Pick a part, then click two holes.");
  text("Drag the bench to turn, scroll to zoom.");
  text("Ctrl+B and Ctrl+I hide the panels.");
  return out;
}

// ---- input ------------------------------------------------------------------

Inspector::Choice Inspector::press(Vector2 mouse) {
  using K = Widget::Kind;
  for (const Widget& wd : layout()) {
    if (!CheckCollisionPointRec(mouse, wd.r)) continue;
    if (wd.kind == K::Button) return {wd.action};
    if (wd.kind == K::Stepper) {
      if (mouse.x < wd.r.x + wd.r.width - 56) return {Action::TypeValue};
      return {mouse.x < wd.r.x + wd.r.width - 28 ? Action::ValueDown : Action::ValueUp};
    }
    if (wd.kind == K::Swatches) {
      const float each = wd.r.width / float(kWireColors);
      return {Action::Colour, std::clamp(int((mouse.x - wd.r.x) / each), 0, kWireColors - 1)};
    }
    if (wd.kind == K::Slider) {
      sliding_ = true;
      slider_ = wd.r;
      return drag(mouse);
    }
  }
  return {};
}

Inspector::Choice Inspector::drag(Vector2 mouse) {
  if (!sliding_) return {};
  return {Action::Position, 0, std::clamp((mouse.x - slider_.x - 6) / (slider_.width - 12), 0.0f, 1.0f)};
}

// ---- drawing ----------------------------------------------------------------

void Inspector::drawTrace(Rectangle r) const {
  DrawRectangleRec(r, {16, 18, 22, 255});
  DrawRectangleLinesEx(r, 1.0f, kPanelEdge);
  DrawRectangleRec({r.x + 1, r.y + r.height / 2, r.width - 2, 1}, {255, 255, 255, 24});
  // Each trace is scaled to its own peak.
  auto trace = [&](const std::vector<float>& data, Color c) {
    if (data.size() < 2) return;
    float peak = 1e-9f;
    for (float v : data) peak = std::max(peak, std::fabs(v));
    const float mid = r.y + r.height / 2, scale = (r.height / 2 - 5) / peak;
    for (size_t i = 1; i < data.size(); ++i)
      DrawLineEx({r.x + r.width * float(i - 1) / float(kHistory - 1), mid - data[i - 1] * scale},
                 {r.x + r.width * float(i) / float(kHistory - 1), mid - data[i] * scale}, 1.5f, c);
  };
  trace(historyV_, {120, 200, 255, 255});
  trace(historyI_, kGold);
}

void Inspector::draw() {
  using K = Widget::Kind;
  const Rectangle panel = rightPanel();
  DrawRectangleRec(panel, kPanel);
  DrawRectangleRec({panel.x, panel.y, 1, panel.height}, kPanelEdge);
  const float x = panel.x + kPad, w = panel.width - 2 * kPad;

  // The title block: what this is, and a picture of it.
  const Part* p = editor_.selectedPart();
  const CatalogEntry* e = p ? model_.entryOf(*p) : editor_.tool == Tool::Place ? model_.catalog().find(editor_.placing) : nullptr;
  g_.text(p ? "INSPECTOR" : editor_.placingSomething() ? "IN HAND" : "INSPECTOR", x, panel.y + 7, 10, kFaint, true);
  const std::string title = p ? hud_.titleOf(*p) : editor_.tool == Tool::Wire ? "Jumper wire" : e ? e->label : "Nothing selected";
  const float picture = e ? 32.0f : 0.0f;
  g_.text(g_.fit(title, 13, w - picture - 6, true).c_str(), x, panel.y + 19, 13, kText, true);
  const std::string about = e ? e->description : p || editor_.tool == Tool::Wire ? "Joins two holes" : "Click a part on the bench";
  g_.text(g_.fit(about, 11, w - picture - 6).c_str(), x, panel.y + 34, 11, kDim);
  if (e) pictures_.draw(*e, {panel.x + panel.width - kPad - picture, panel.y + 14, picture, picture});
  DrawRectangleRec({panel.x + 1, panel.y + kHeader, panel.width - 1, 1}, kPanelEdge);

  BeginScissorMode(int(panel.x), int(panel.y + kHeader + 1), int(panel.width), int(panel.height - kHeader - 1));
  for (const Widget& wd : layout()) {
    const Rectangle r = wd.r;
    const bool over = hot(r);
    switch (wd.kind) {
      case K::Heading: g_.text(wd.a.c_str(), r.x, r.y, 10, kFaint, true); break;
      case K::Text: g_.text(g_.fit(wd.a, 11, r.width).c_str(), r.x, r.y, 11, kDim); break;
      case K::Row:
        if (wd.wide) {  // a chip's pins: the left leg at the left, its partner on the right
          g_.code(wd.a.c_str(), r.x, r.y + 1, 11, kDim);
          g_.code(wd.b.c_str(), r.x + r.width - g_.codeAdvance(11) * float(wd.b.size()), r.y + 1, 11, kDim);
        } else {
          g_.text(wd.a.c_str(), r.x, r.y + 1, 11, kDim);
          const std::string value = g_.fit(wd.b, 12, r.width - g_.width(wd.a.c_str(), 11) - 10, true);
          g_.text(value.c_str(), r.x + r.width - g_.width(value.c_str(), 12, true), r.y, 12, kText, true);
        }
        break;
      case K::Stepper: {
        // [ label   value ] [-] [+]: click the value to type one.
        const Rectangle field = {r.x, r.y, r.width - 52, r.height};
        fillRound(field, 4, {18, 19, 24, 255});
        strokeRound(field, 4, 1.0f, editor_.typing ? kAccent : over && GetMousePosition().x < field.x + field.width ? kFaint : kPanelEdge);
        g_.text(wd.a.c_str(), field.x + 7, field.y + 6, 11, kFaint);
        g_.text(wd.b.c_str(), field.x + field.width - 7 - g_.width(wd.b.c_str(), 12, true), field.y + 5, 12, kText, true);
        const char* signs[2] = {"-", "+"};
        for (int i = 0; i < 2; ++i) {
          const Rectangle b = {r.x + r.width - 48 + 25.0f * i, r.y, 23, r.height};
          fillRound(b, 4, hot(b) ? kHover : kRaised);
          g_.text(signs[i], b.x + (b.width - g_.width(signs[i], 13, true)) / 2, b.y + 4, 13, kText, true);
        }
        break;
      }
      case K::Slider: {
        const Part* part = editor_.selectedPart();
        const float t = part ? float(part->position) : 0.0f;
        g_.text(wd.a.c_str(), r.x, r.y, 11, kDim);
        g_.text(wd.b.c_str(), r.x + r.width - g_.width(wd.b.c_str(), 12, true), r.y - 1, 12, kText, true);
        const float trackY = r.y + 24, left = r.x + 6, right = r.x + r.width - 6;
        fillRound({left, trackY - 1.5f, right - left, 3}, 1.5f, {58, 62, 74, 255});
        fillRound({left, trackY - 1.5f, std::max(3.0f, (right - left) * t), 3}, 1.5f, kAccent);
        DrawCircleV({left + (right - left) * t, trackY}, sliding_ || over ? 6.5f : 5.5f, kText);
        break;
      }
      case K::Swatches: {
        const Part* part = editor_.selectedPart();
        const float each = r.width / float(kWireColors);
        for (int i = 0; i < kWireColors; ++i) {
          const Rectangle s = {r.x + each * i + 1, r.y, each - 3, r.height};
          fillRound(s, 3, shapes::wireColor(i));
          if (part && part->color == i) strokeRound({s.x - 2, s.y - 2, s.width + 4, s.height + 4}, 4, 1.5f, kText);
        }
        break;
      }
      case K::Button:
        fillRound(r, 4, over ? kHover : kRaised);
        strokeRound(r, 4, 1.0f, wd.action == Action::Remove && over ? kWarn : kPanelEdge);
        g_.text(wd.a.c_str(), r.x + (r.width - g_.width(wd.a.c_str(), 12)) / 2, r.y + 5, 12, kText);
        break;
      case K::Trace: drawTrace(r); break;
    }
  }
  EndScissorMode();
}
