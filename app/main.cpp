// Entry point: reads the command line, opens the window (or the browser
// canvas) and runs the App until it is closed.
//
// Usage: breadsim [file ...] [--size W H] [--mute] [--screenshot out.png [scenario] [frames]]
//
//   file          a saved board (.bsim) or a component library (SPICE or Qucs .lib),
//                 the same as dropping it on the window
//   --size        window size, default 1360 x 800
//   --mute        start without sound (M toggles it while running)
//   --screenshot  render off-screen, save one frame and exit. Scenarios:
//                 any example's id (counter is the default; also chaser, binary,
//                 alarm, dimmer, blinker, switch), build (a scripted play-through),
//                 tone, code (the program editor), scope, wiring (pin labels and the hole tooltip), minimal (both panels hidden), tools (undo, typed values, the clock,
//                 the voltage view), inventory, menu, examples

#include <cstdio>
#include <string>
#include <vector>

#include <raylib.h>

#include "app.hpp"
#include "scripted.hpp"

#ifdef __EMSCRIPTEN__
#include <emscripten/emscripten.h>
#endif

namespace {

struct Arguments {
  int width = 1360, height = 800;
  std::vector<const char*> files;
  const char* capture = nullptr;  // where to save the screenshot, if one was asked for
  const char* scenario = "counter";
  int frames = 40;                // frames to run before the screenshot
  bool mute = false;              // do not open the sound device
};

Arguments parse(int argc, char** argv) {
  Arguments a;
  auto isValue = [&](int i) { return i < argc && argv[i][0] != '-'; };
  for (int i = 1; i < argc; ++i) {
    if (TextIsEqual(argv[i], "--screenshot") && i + 1 < argc) {
      a.capture = argv[++i];
      if (isValue(i + 1)) a.scenario = argv[++i];
      if (isValue(i + 1)) a.frames = TextToInteger(argv[++i]);
    } else if (TextIsEqual(argv[i], "--mute")) {
      a.mute = true;
    } else if (TextIsEqual(argv[i], "--size") && i + 2 < argc) {
      a.width = TextToInteger(argv[++i]);
      a.height = TextToInteger(argv[++i]);
    } else if (argv[i][0] != '-') {
      a.files.push_back(argv[i]);
    }
  }
  return a;
}

#ifdef __EMSCRIPTEN__
// raylib does not survive a missing GL context in a browser, so test first and say so plainly.
bool browserHasWebGl() {
  const bool ok = EM_ASM_INT({ return document.createElement('canvas').getContext('webgl') ? 1 : 0; });
  if (!ok)
    EM_ASM({
      document.body.innerHTML =
          '<p style="color:#e1e4eb;font:16px sans-serif;padding:24px">breadsim needs WebGL, ' +
          'which this browser has switched off or does not support.</p>';
    });
  return ok;
}
#endif

App* app = nullptr;

#ifndef __EMSCRIPTEN__
// Sets up the asked-for scene, lets it run, saves one frame.
void runScreenshot(App& a, const Arguments& args) {
  a.fixedStep = true;
  a.files.slotPath = std::string(args.capture) + ".bsim";  // keep test saves out of the real slot
  scripted::Outcome outcome;
  if (bsim::exampleIndex(args.scenario) >= 0) a.loadExample(args.scenario);  // any example, by its id
  if (TextIsEqual(args.scenario, "build")) outcome = scripted::build(a);
  if (TextIsEqual(args.scenario, "tone")) scripted::playTone(a);
  if (TextIsEqual(args.scenario, "code")) scripted::editCode(a);
  if (TextIsEqual(args.scenario, "scope")) scripted::useScope(a);
  if (TextIsEqual(args.scenario, "tools")) scripted::useTools(a);
  if (TextIsEqual(args.scenario, "wiring")) scripted::wiring(a);
  if (TextIsEqual(args.scenario, "minimal")) {  // both panels hidden: only the bars and the bench
    a.loadExample("chaser");
    ui::showParts = ui::showInspector = false;
  }
  if (TextIsEqual(TextSubtext(args.scenario, 0, 5), "parts")) scripted::showcase(a, args.scenario[5] - '0', TextFindIndex(args.scenario, "top") > 0 ? 1 : TextFindIndex(args.scenario, "low") > 0 ? 2 : 0);
  double total = 0.0, sim = 0.0, present = 0.0;
  for (int i = 0; i < args.frames; ++i) {
    a.frame();
    total += a.lastFrameMs, sim += a.lastSimMs, present += a.lastPresentMs;
  }
  if (TextIsEqual(args.scenario, "inventory")) {
    a.inventory.focus(true);
    a.inventory.query = "sensor";
  }
  if (TextIsEqual(args.scenario, "menu")) a.toolbar.openMenu("View");
  if (TextIsEqual(args.scenario, "examples")) a.toolbar.openMenu("Examples");
  a.frame(args.capture);
  const double n = args.frames > 0 ? args.frames : 1;
  std::printf("frame: %d mesh draws; %.2f ms a frame on average: simulation %.2f, presenting %.2f, the rest %.2f\n", a.lastDrawCalls,
              total / n, sim / n, present / n, (total - sim - present) / n);
  scripted::report(a, outcome);
}
#endif

}  // namespace

int main(int argc, char** argv) {
  [[maybe_unused]] Arguments args = parse(argc, argv);

  unsigned flags = FLAG_MSAA_4X_HINT | FLAG_WINDOW_RESIZABLE;
#ifdef __EMSCRIPTEN__
  if (!browserHasWebGl()) return 1;
  args.width = EM_ASM_INT({ return window.innerWidth; });
  args.height = EM_ASM_INT({ return window.innerHeight; });
#else
  flags |= FLAG_WINDOW_HIGHDPI | (args.capture ? FLAG_WINDOW_HIDDEN : 0);
#endif
  SetConfigFlags(flags);
  SetTraceLogLevel(LOG_WARNING);
  InitWindow(args.width, args.height, "breadsim");
  if (!IsWindowReady()) return 1;
  SetExitKey(KEY_NULL);  // Esc opens the menu; it must not quit
  SetWindowMinSize(980, 620);

  static App instance;
  app = &instance;

#ifdef __EMSCRIPTEN__
  instance.start("assets");
  if (instance.files.load(true)) instance.boardReplaced();  // pick up where the last visit left off
  instance.audio.start();
  emscripten_set_main_loop([] { app->frame(); }, 0, 1);
#else
  instance.start(std::string(GetApplicationDirectory()) + "assets");
  if (!args.capture && instance.files.load(true)) instance.boardReplaced();
  for (const char* file : args.files)
    if (instance.files.open(file)) instance.boardReplaced();

  if (args.capture) {
    runScreenshot(instance, args);  // silent: a screenshot run never opens the sound device
  } else {
    if (!args.mute) instance.audio.start();
    SetTargetFPS(60);
    while (!instance.wantsQuit && !WindowShouldClose()) instance.frame();
    instance.audio.stop();
  }
#endif
  CloseWindow();
  return 0;
}
