#include "scripted.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <optional>
#include <vector>

#include "bsim/board/storage.hpp"
#include "format.hpp"
#include "picking.hpp"
#include "shapes.hpp"

using namespace bsim;
using shapes::pos;
using Rail = Breadboard::Rail;

namespace scripted {

namespace {

const auto H = HoleRef::strip;
const auto P = HoleRef::power;

Vector2 onScreen(const App& app, const HoleRef& h) { return GetWorldToScreen(pos(h), app.camera.view()); }

// Every hole must be found again from where it appears on screen.
int holesNotPickable(const App& app) {
  int bad = 0;
  auto check = [&](const HoleRef& h) {
    if (!app.model.exists(h)) return;
    const auto found = pick::holeAt(app.model, app.camera.view(), onScreen(app, h));
    if (!found || !(*found == h)) ++bad;
  };
  for (int row = 1; row <= app.model.rows(); ++row) {
    for (char col = 'a'; col <= 'j'; ++col) check(H(col, row));
    for (Rail r : {Rail::TopPlus, Rail::TopMinus, Rail::BottomPlus, Rail::BottomMinus}) check(P(r, row));
  }
  return bad;
}

// Takes a part from the inventory the way a player would: open it, type the name, click the tile.
bool takeFromInventory(App& app, const char* entry) {
  app.inventory.setOpen(true);
  app.inventory.query = entry;
  app.inventory.category = "All";
  const std::vector<size_t>& shown = app.inventory.shown();
  bool found = false;
  for (int i = 0; i < int(shown.size()) && !found; ++i)
    if (app.model.catalog().entries()[shown[i]].name == entry) {
      app.clickHud(ui::centre(app.inventory.tileRect(i)));
      found = true;
    }
  if (app.inventory.open) app.inventory.setOpen(false);
  return found;
}

// A screen position where a press is certain to take hold of this part (and, if
// asked, of its b leg) rather than of something in front of it.
std::optional<Vector2> grabPoint(const App& app, int id, bool legB) {
  const Camera3D view = app.camera.view();
  for (const Vector3& point : pick::outline(*app.model.find(id))) {
    const Vector2 screen = GetWorldToScreen(point, view);
    const pick::Hit hit = pick::hitAt(app.model, view, screen);
    if (hit.id == id && (!legB || hit.t > 0.8f) && !app.mouseOverHud(screen)) return screen;
  }
  return std::nullopt;
}

}  // namespace

Outcome build(App& app) {
  app.loadExample("switch");
  const Camera3D view = app.camera.view();
  int notFound = 0;
  // `entry` null means a jumper wire, taken from its hotbar slot.
  auto place = [&](const char* entry, const HoleRef& a, const HoleRef& b) {
    if (entry) notFound += !takeFromInventory(app, entry);
    else app.clickHud(ui::centre(app.hud.slotRect(1)));
    app.editor.click(view, onScreen(app, a));
    app.editor.click(view, onScreen(app, b));
    return app.editor.selected;
  };

  const size_t before = app.model.parts().size();
  // A potentiometer across the supply sets the base current of a 2N2222 driving a green LED.
  place(nullptr, P(Rail::TopPlus, 20), H('a', 20));
  const int pot = place("Potentiometer", H('c', 20), H('c', 22));
  place(nullptr, H('a', 22), H('h', 22));
  place(nullptr, H('j', 22), P(Rail::BottomMinus, 22));
  const int baseResistor = place("Resistor", H('b', 21), H('b', 26));
  const int transistor = place("2N2222", H('d', 25), H('d', 27));  // E 25, B 26, C 27
  place(nullptr, H('a', 25), H('g', 25));
  place(nullptr, H('i', 25), P(Rail::BottomMinus, 25));
  place("LED_GREEN", H('c', 28), H('c', 27));
  const int collectorResistor = place("Resistor", P(Rail::TopPlus, 28), H('a', 28));
  // From the downloaded library: a 5.1 V Zener fed through a resistor, with an upright capacitor across it.
  place("Resistor", P(Rail::TopPlus, 15), H('a', 15));
  place("1N4733A", H('c', 18), H('c', 15));  // cathode on the resistor's strip
  place(nullptr, H('a', 18), P(Rail::BottomMinus, 17));
  place("Capacitor", H('e', 15), H('e', 18));
  place("IRF510", H('h', 4), H('h', 6));     // a power MOSFET, just to look at
  const bool inHand = app.editor.slots[app.editor.activeSlot].entry == "IRF510";  // picking a part puts it in the hotbar
  place("LED_RED", H('d', 25), H('c', 24));  // d25 is taken: must do nothing
  // A chip goes down with one click anywhere in its first row; a second one on top of it is refused.
  notFound += !takeFromInventory(app, "NE555");
  app.editor.click(view, onScreen(app, H('b', 19)));
  const Part* timer = app.editor.selectedPart();
  const bool chipPlaced = timer && timer->kind == PartKind::Chip && timer->pins.size() == 8 && timer->pins[0] == H('f', 19);
  app.editor.click(view, onScreen(app, H('b', 20)));
  const size_t placed = app.model.parts().size() - before;

  app.clickHud(ui::centre(app.hud.slotRect(0)));  // back to the hand
  app.editor.selected = pot;
  for (int i = 0; i < 6; ++i) app.editor.nudge(-1);  // turn the knob toward the supply end
  app.editor.selected = baseResistor;
  for (int i = 0; i < 8; ++i) app.editor.nudge(+1);  // 470 -> 2.2 k

  // Drag one leg to a free hole, then to a taken one; then drag a whole part.
  const Part* r = app.model.find(collectorResistor);
  bool legMoved = false, refused = false, bodyMoved = false;
  if (const auto grab = grabPoint(app, collectorResistor, true)) {
    app.editor.beginDrag(view, *grab);
    app.editor.endDrag(view, onScreen(app, H('b', 28)));
    legMoved = r->b == H('b', 28);
  }
  if (const auto grab = grabPoint(app, collectorResistor, true)) {
    app.editor.beginDrag(view, *grab);
    app.editor.endDrag(view, onScreen(app, H('c', 28)));
    refused = r->b == H('b', 28);
  }
  const Part* t = app.model.find(transistor);
  if (const auto grab = grabPoint(app, transistor, false)) {
    app.editor.beginDrag(view, *grab);
    app.editor.endDrag(view, Vector2Add(*grab, Vector2Subtract(onScreen(app, H('e', 26)), onScreen(app, H('d', 26)))));
    bodyMoved = t->a == H('e', 25) && t->mid == H('e', 26) && t->b == H('e', 27);
  }

  // Tabs and typing narrow the inventory.
  app.inventory.category = "NPN transistors";
  const size_t npn = app.inventory.shown().size();
  app.inventory.category = "All";
  app.inventory.query = "zener";
  const size_t zenerHits = app.inventory.shown().size();
  app.inventory.query.clear();

  // Save, wreck the board, load it back.
  const std::string saved = saveBoard(app.model);
  app.files.save();
  app.model.clear();
  const bool reloaded = app.files.load() && saveBoard(app.model) == saved;
  app.boardReplaced();

  Outcome outcome;
  for (const Part& p : app.model.parts()) {  // ids are new after a load
    if (p.model == "LED_GREEN") outcome.led = p.id;
    if (p.model == "2N2222") outcome.transistor = p.id;
    if (p.model == "1N4733A") outcome.zener = p.id;
  }
  if (outcome.transistor >= 0)
    if (const auto grab = grabPoint(app, outcome.transistor, false)) app.editor.click(view, *grab);  // select it: its tag appears

  std::printf("scripted: catalog %zu parts (%zu NPN, %zu match \"zener\"), %zu part pictures, %d not found, placed %zu of 16, chip placed with one click=%d\n",
              app.model.catalog().entries().size(), npn, zenerHits, app.pictures.count(), notFound, placed, chipPlaced);
  std::printf("scripted: holes not pickable=%d, leg moved=%d, occupied refused=%d, transistor moved=%d, "
              "save+load identical=%d, transistor selected=%d, picked part went to the hotbar=%d\n",
              holesNotPickable(app), legMoved, refused, bodyMoved, reloaded, app.editor.selected == outcome.transistor, inHand);
  return outcome;
}

void playTone(App& app) {
  app.loadExample("theremin");
  const Camera3D view = app.camera.view();
  int button = -1, sensor = -1;
  for (const Part& p : app.model.parts()) {
    if (p.model == "Push button") button = p.id;
    if (p.model == "LDR") sensor = p.id;
  }

  // Runs some frames while taking samples off the queue as a sound device would
  // (one frame's worth per frame), and returns what the device would have played.
  auto listen = [&](int frames) {
    std::vector<float> heard;
    for (int i = 0; i < frames; ++i) {
      app.frame();
      float out[AudioOut::kSampleRate / 60];
      AudioOut::pull(out, AudioOut::kSampleRate / 60);
      heard.insert(heard.end(), out, out + AudioOut::kSampleRate / 60);
    }
    return heard;
  };
  auto peakOf = [](const std::vector<float>& v) {
    float peak = 0.0f;
    for (float x : v) peak = std::max(peak, std::fabs(x));
    return peak;
  };
  auto pitchOf = [](const std::vector<float>& v) {  // upward zero crossings per second, over the second half
    int rising = 0;
    const size_t from = v.size() / 2;
    for (size_t i = from + 1; i < v.size(); ++i) rising += v[i - 1] <= 0.0f && v[i] > 0.0f;
    return rising * double(AudioOut::kSampleRate) / double(v.size() - from);
  };

  const std::vector<float> quiet = listen(30);

  // Press and hold the button where it is on screen.
  const auto grab = grabPoint(app, button, false);
  const bool held = grab && app.editor.pressButtonAt(view, *grab);
  const std::vector<float> tone = listen(60);

  // More light on the sensor: the pitch goes up.
  app.editor.selected = sensor;
  for (int i = 0; i < 3; ++i) app.editor.nudge(+1);
  const std::vector<float> higher = listen(60);

  // Let go: silence again.
  app.editor.releaseButton();
  const std::vector<float> after = listen(40);

  std::printf("scripted tone: button held=%d; heard peak %.3f before, %.3f while held, %.3f at the end (volume %.2f)\n", held,
              peakOf(quiet), peakOf(tone), peakOf({after.end() - 600, after.end()}), app.audio.volume);
  std::printf("scripted tone: about %.0f Hz, then %.0f Hz with more light on the sensor\n", pitchOf(tone), pitchOf(higher));
  if (grab) app.editor.pressButtonAt(view, *grab);  // held again, so the screenshot shows it sounding
  listen(8);
}

void editCode(App& app) {
  app.loadExample("alarm");
  int chip = -1, sensor = -1;
  for (const Part& p : app.model.parts()) {
    if (p.model == "Micro 8") chip = p.id;
    if (p.model == "Water sensor") sensor = p.id;
  }
  for (int i = 0; i < 70; ++i) app.frame();
  const size_t dryLines = app.model.chipConsole(chip).size();
  app.model.setPosition(sensor, 0.8);
  for (int i = 0; i < 40; ++i) app.frame();
  std::printf("alarm: %zu line(s) printed dry, %zu after wetting; sounders %s\n", dryLines, app.model.chipConsole(chip).size(),
              app.model.hasSounders() ? "present" : "missing");

  app.editor.selected = chip;
  const bool opened = app.code.show(chip);
  const bool same = app.code.text() == kWaterAlarmProgram;
  // A mistake first: the chip must say where.
  app.code.setText("function loop()\n  digitalWrite(0, HIGH)\n  oops()\nend\n");
  app.code.upload();
  for (int i = 0; i < 5; ++i) app.frame();
  std::printf("editor: opened %d, shows the program %d, a mistake gives \"%s\"\n", int(opened), int(same),
              app.model.chipState(chip).c_str());
  // Then a working program, typed in.
  app.code.setText("");
  app.code.insert("-- Counts once a tenth of a second.\nlocal n = 0\n\nfunction setup()\n  pinMode(0, OUTPUT)\nend\n\n"
                  "function loop()\n  n = n + 1\n  print(\"count \" .. n)\n  digitalWrite(0, n % 2)\n  delay(100)\nend\n");
  app.code.upload();
  for (int i = 0; i < 60; ++i) app.frame();
  // Editing: find a word, replace it, undo, redo.
  const bool found = app.code.find("count ");
  const std::string picked = app.code.selectedText();
  app.code.insert("tick ");
  const bool replaced = app.code.text().find("\"tick \"") != std::string::npos;
  app.code.undo();
  const bool undone = app.code.text().find("\"count \"") != std::string::npos && app.code.text().find("tick") == std::string::npos;
  app.code.redo();
  const bool redone = app.code.text().find("\"tick \"") != std::string::npos;
  app.code.undo();
  app.code.selectAll();
  const bool all = app.code.selectedText() + "\n" == app.code.text();
  app.code.find("digitalWrite");
  std::printf("editor: find %d (\"%s\"), replace %d, undo %d, redo %d, select all %d\n", int(found), picked.c_str(), int(replaced),
              int(undone), int(redone), int(all));
  const std::vector<std::string> console = app.model.chipConsole(chip);
  std::printf("editor: after typing a counter, chip is %s and last printed \"%s\"\n", app.model.chipState(chip).c_str(),
              console.empty() ? "" : console.back().c_str());
}

void useScope(App& app) {
  app.loadExample("chaser");
  app.scope.open = true;
  app.model.setProbe(0, HoleRef::strip('g', 4));  // the 555's output
  app.model.setProbe(1, HoleRef::strip('a', 4));  // its timing capacitor
  for (int i = 0; i < 150; ++i) app.frame();
  const Scope::Reading out = app.scope.reading(0), cap = app.scope.reading(1);
  std::printf("scope: output %.2f to %.2f V at %.2f Hz, on %.0f %%; capacitor %.2f to %.2f V (a third and two thirds of 9 V are 3 and 6)\n",
              out.low, out.high, out.hertz, out.duty * 100, cap.low, cap.high);
  app.scope.handleKeys();
}

void report(const App& app, const Outcome& o) {
  if (o.led < 0 || o.transistor < 0 || o.zener < 0) return;
  std::printf("scripted circuit after reload: LED %s, transistor Ic %s, Zener holds %.2f V\n",
              format::amps(app.model.current(o.led)).c_str(), format::amps(app.model.current(o.transistor)).c_str(),
              -app.model.voltage(o.zener));
}

}  // namespace scripted
