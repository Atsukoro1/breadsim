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

// Takes a part from the parts panel the way a person would: type its name in the search, click its row.
bool takeFromInventory(App& app, const char* entry) {
  app.inventory.focus(true);
  app.inventory.query = entry;
  bool found = false;
  for (size_t index : app.inventory.shown())
    if (!found && app.model.catalog().entries()[index].name == entry) {
      app.clickHud(ui::centre(app.inventory.rowOf(index)));
      found = true;
    }
  app.inventory.query.clear();
  app.inventory.focus(false);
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
    else app.act({Toolbar::Action::Tool, 1});
    const size_t had = app.model.parts().size();
    app.editor.click(view, onScreen(app, a));
    app.editor.click(view, onScreen(app, b));
    if (app.model.parts().size() == had)
      std::printf("scripted: %s did not go in at %s-%s\n", entry ? entry : "wire", holeToText(a).c_str(), holeToText(b).c_str());
    return app.editor.selected;
  };

  const size_t before = app.model.parts().size();
  // A potentiometer across the supply sets the base current of a 2N2222 driving a green LED.
  place(nullptr, P(Rail::TopPlus, 20), H('a', 20));
  const int pot = place("Potentiometer", H('c', 20), H('c', 22));
  place(nullptr, H('a', 22), H('h', 22));
  place(nullptr, H('j', 22), P(Rail::BottomMinus, 22));
  const int baseResistor = place("Resistor", H('a', 21), H('a', 26));
  const int transistor = place("2N2222", H('e', 25), H('e', 27));  // E 25, B 26, C 27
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
  place("LED_RED", H('e', 25), H('c', 24));  // e25 is taken: must do nothing
  // A chip goes down with one click anywhere in its first row; a second one on top of it is refused.
  notFound += !takeFromInventory(app, "NE555");
  app.editor.click(view, onScreen(app, H('b', 19)));
  const Part* timer = app.editor.selectedPart();
  const bool chipPlaced = timer && timer->kind == PartKind::Chip && timer->pins.size() == 8 && timer->pins[0] == H('f', 19);
  app.editor.click(view, onScreen(app, H('b', 20)));
  const size_t placed = app.model.parts().size() - before;

  app.act({Toolbar::Action::Tool, 0});  // back to the hand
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
    app.editor.endDrag(view, Vector2Add(*grab, Vector2Subtract(onScreen(app, H('d', 26)), onScreen(app, H('e', 26)))));
    bodyMoved = t->a == H('d', 25) && t->mid == H('d', 26) && t->b == H('d', 27);
  }

  // Tabs and typing narrow the inventory.
  const size_t npn = app.inventory.countIn("NPN transistors");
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

void useTools(App& app) {
  app.loadExample("blinker");
  app.history.reset();
  for (int i = 0; i < 30; ++i) app.frame();
  const Camera3D view = app.camera.view();
  auto press = [&](Toolbar::Action wanted) { app.act({wanted, -1}); };
  const size_t parts = app.model.parts().size();

  // Undo and redo, through the same calls the menus make.
  const Part* resistor = nullptr;
  const Part* led = nullptr;
  const Part* wire = nullptr;
  auto findParts = [&] {
    resistor = led = wire = nullptr;
    for (const Part& p : app.model.parts()) {
      if (p.kind == PartKind::Resistor && !resistor) resistor = &p;
      if (p.kind == PartKind::Led && !led) led = &p;
      if (p.kind == PartKind::Wire && !p.a.onRail && !p.b.onRail && !wire) wire = &p;
    }
  };
  findParts();
  app.model.remove(led->id);
  app.frame();
  const size_t afterRemove = app.model.parts().size();
  press(Toolbar::Action::Undo);
  app.frame();
  const size_t afterUndo = app.model.parts().size();
  press(Toolbar::Action::Redo);
  app.frame();
  const size_t afterRedo = app.model.parts().size();
  app.undo();
  app.frame();
  std::printf("undo: %zu parts, one removed %zu, undone %zu, redone %zu, undone again %zu\n", parts, afterRemove, afterUndo,
              afterRedo, app.model.parts().size());

  // A typed value.
  findParts();
  app.editor.selectSlot(0);
  app.editor.selected = resistor->id;
  app.editor.beginTyping();
  app.editor.typing = "4k7";
  const auto typed = app.editor.typedValue();
  if (typed) app.model.setValue(resistor->id, *typed);
  app.editor.typing.reset();
  std::printf("typed 4k7: the resistor is now %.0f ohms\n", app.model.find(resistor->id)->value);
  app.frame();

  // A copy of it, placed on free holes, has the same value.
  app.editor.duplicateSelected();
  app.editor.click(view, onScreen(app, H('b', 27)));
  app.editor.click(view, onScreen(app, H('b', 30)));
  const Part& copy = app.model.parts().back();
  std::printf("copy: a %s of %.0f ohms at b27-b30\n", copy.model.c_str(), copy.value);
  app.model.remove(copy.id);
  app.editor.selectSlot(0);

  // Flip the LED: it goes dark, flip it back.
  findParts();
  for (int i = 0; i < 60; ++i) app.frame();
  double peakBefore = 0, peakFlipped = 0;
  for (int i = 0; i < 120; ++i) app.frame(), peakBefore = std::max(peakBefore, app.model.current(led->id));
  app.editor.selected = led->id;
  app.editor.flipSelected();
  for (int i = 0; i < 120; ++i) app.frame(), peakFlipped = std::max(peakFlipped, std::fabs(app.model.current(led->id)));
  app.editor.flipSelected();
  std::printf("flip: LED peak %s, flipped %s\n", format::amps(peakBefore).c_str(), format::amps(peakFlipped).c_str());

  // Wire colour.
  if (wire) {
    const int before = wire->color;
    app.editor.selected = wire->id;
    app.editor.nudge(+1);
    std::printf("wire colour: %s to %s\n", kWireColorNames[before], kWireColorNames[app.model.find(wire->id)->color]);
  }
  app.editor.selected = -1;

  // The clock.
  const double t0 = app.model.time();
  press(Toolbar::Action::Pause);
  for (int i = 0; i < 10; ++i) app.frame();
  const double paused = app.model.time() - t0;
  press(Toolbar::Action::Step);
  app.frame();
  const double stepped = app.model.time() - t0;
  press(Toolbar::Action::Pause);
  press(Toolbar::Action::Speed);
  const double t1 = app.model.time();
  for (int i = 0; i < 60; ++i) app.frame();
  const double slow = app.model.time() - t1;
  app.setSpeed(0);
  std::printf("clock: paused 10 frames %.1f ms, one step %.1f ms, a second at %s took %.1f ms of circuit time\n", paused * 1e3,
              stepped * 1e3, "1/10", slow * 1e3);

  press(Toolbar::Action::Voltage);
  std::printf("voltage view %s; a plus rail hole reads %.2f V\n", app.showVoltage ? "on" : "off",
              app.model.holeVoltage(P(Rail::TopPlus, 3)).value_or(-1));
}

void showcase(App& app, int group, int view) {
  BoardModel& m = app.model;
  m.clear();
  m.allowOverlaps(true);  // a display case, not a circuit
  app.boardReplaced();
  auto put = [&](const char* name, const HoleRef& a, const HoleRef& b) {
    if (m.place(name, a, b) < 0) std::printf("showcase: %s did not go in at %s-%s\n", name, holeToText(a).c_str(), holeToText(b).c_str());
  };
  auto click = [&](const char* name, const HoleRef& at) {  // a chip or a row module, the way the editor puts one down
    const auto ends = m.chipEnds(name, at);
    if (ends) put(name, ends->first, ends->second);
    else std::printf("showcase: %s has no one-click placement\n", name);
  };
  switch (group) {
    case 1:
      click("NE555", H('e', 2));
      click("CD4026", H('e', 7));
      click("L293D", H('e', 16));
      click("Relay", H('e', 25));
      break;
    case 2:
      click("Nano", H('e', 2));
      click("LED_BAR", H('e', 19));
      break;
    case 3:
      click("7SEG_RED", H('e', 2));
      click("Micro 28", H('e', 9));
      click("LM358", H('e', 25));
      break;
    case 4:
      click("LCD 16x2", H('a', 2));
      put("Servo SG90", H('i', 2), H('i', 4));
      click("HC-SR04", H('i', 8));
      put("TMP36", H('i', 13), H('i', 15));
      put("PIR sensor", H('i', 18), H('i', 20));
      click("Joystick", H('i', 23));
      put("7805", H('g', 28), H('g', 30));
      break;
    default:
      put("Resistor", H('a', 2), H('a', 6));
      put("Capacitor", H('c', 2), H('c', 4));
      put("Potentiometer", H('a', 9), H('a', 11));
      put("LED_RED", H('c', 9), H('c', 10));
      put("RGB_LED", H('c', 13), H('c', 16));
      put("2N3904", H('a', 14), H('a', 16));
      put("IRF510", H('a', 19), H('a', 21));
      put("1N4148", H('c', 19), H('c', 23));
      put("Switch", H('a', 24), H('a', 26));
      put("Push button", H('e', 24), H('f', 26));
      put("Slide switch", H('a', 28), H('a', 30));
      put("Tilt switch", H('h', 2), H('h', 4));
      put("Buzzer", H('h', 7), H('h', 9));
      put("Speaker", H('h', 12), H('h', 15));
      put("Motor", H('h', 18), H('h', 21));
      put("LDR", H('j', 23), H('j', 25));
      put("Thermistor", H('h', 24), H('h', 26));
      put("Water sensor", H('h', 28), H('h', 30));
      break;
  }
  m.allowOverlaps(false);
  app.camera.target = {15.5f, 0.0f, 0.0f};
  app.camera.distance = 32.0f;
  if (view == 1) {  // straight down, row 1 at the left
    app.camera.pitch = 1.5f;
    app.camera.yaw = 0.0f;
  } else if (view == 2) {  // from the far side, low
    app.camera.yaw = PI - 0.5f;
    app.camera.pitch = 0.35f;
    app.camera.distance = 40.0f;
  }
}

void wiring(App& app) {
  app.loadExample("counter");
  app.pinLabels = true;
  app.act({Toolbar::Action::Tool, 1});
  app.camera.target = {9.0f, 0.0f, 0.5f};  // close in on the 555 and the 4026
  app.camera.distance = 26.0f;
  for (const Part& p : app.model.parts()) {
    if (p.model != "NE555") continue;
    const HoleRef out = p.pins[2];  // pin 3
    for (const HoleRef& h : app.model.geometry().connected(out))
      if (app.model.isFree(h)) {
        SetMousePosition(int(onScreen(app, h).x), int(onScreen(app, h).y));
        std::printf("wiring: over %s the tooltip says \"%s\"\n", holeToText(h).c_str(), app.hud.holeText(h).c_str());
        break;
      }
  }
}

void report(const App& app, const Outcome& o) {
  if (o.led < 0 || o.transistor < 0 || o.zener < 0) return;
  std::printf("scripted circuit after reload: LED %s, transistor Ic %s, Zener holds %.2f V\n",
              format::amps(app.model.current(o.led)).c_str(), format::amps(app.model.current(o.transistor)).c_str(),
              -app.model.voltage(o.zener));
}

}  // namespace scripted
