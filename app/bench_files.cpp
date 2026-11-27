#include "bench_files.hpp"

#include <cstdlib>

#include <raylib.h>

#include "bsim/board/storage.hpp"

#ifdef __EMSCRIPTEN__
#include <emscripten/emscripten.h>
#endif

using namespace bsim;
using ui::kGood;
using ui::kWarn;

namespace {
// The Qucs-S libraries, then the collections converted by tools/import_models.py (which hold no name twice).
const char* const kLibraryFiles[] = {
    "Diodes", "Diodes_Extended", "DiodesSchottky", "Z-Diodes", "GeDiodes", "LEDs", "Transistors",
    "BJT_Extended", "MOSFETs", "NMOSFETs", "PMOSFETs", "JFETs", "Varactor", "MicroCap_diodes",
    "MicroCap_jfets", "MicroCap_nmos", "MicroCap_npn", "MicroCap_pmos", "MicroCap_pnp",
    "MicroCap_schottky", "MicroCap_zener", "QucsVDMOS_nmos", "QucsVDMOS_pmos", "UGR_diodes",
    "UGR_jfets", "UGR_leds", "UGR_nmos", "UGR_npn", "UGR_pmos", "UGR_pnp", "UGR_schottky", "UGR_zener",
};
}

int BenchFiles::loadLibraries(const std::string& directory) {
  int total = 0;
  for (const char* file : kLibraryFiles) {
    char* text = LoadFileText(TextFormat("%s/%s.lib", directory.c_str(), file));
    if (!text) continue;
    total += model_.catalog().importQucs(text);
    UnloadFileText(text);
  }
  return total;
}

bool BenchFiles::applyBoard(const std::string& text, const char* from) {
  const LoadResult r = loadBoard(model_, text);
  if (!r.ok) {
    toast_.say(TextFormat("%s is not a breadsim board", from), kWarn);
    return false;
  }
  if (r.skipped) toast_.say(TextFormat("Loaded %d parts; %d could not be placed", r.placed, r.skipped), kWarn);
  else toast_.say(TextFormat("Bench loaded: %d parts", r.placed));
  return true;
}

bool BenchFiles::open(const char* path) {
  char* text = LoadFileText(path);
  if (!text) {
    toast_.say(TextFormat("Could not read %s", GetFileName(path)), kWarn);
    return false;
  }
  const std::string content = text;
  UnloadFileText(text);
  if (content.rfind("breadsim-board", 0) == 0) return applyBoard(content, GetFileName(path));

  // Otherwise it is a component library, in one of the two formats.
  const bool qucs = content.find("<Qucs Library") != std::string::npos;
  const int n = qucs ? model_.catalog().importQucs(content) : model_.catalog().importSpice(content);
  if (n > 0) toast_.say(TextFormat("Added %d part%s from %s", n, n == 1 ? "" : "s", GetFileName(path)));
  else toast_.say(TextFormat("No usable models in %s", GetFileName(path)), kWarn);
  return false;
}

void BenchFiles::save() {
  const std::string text = saveBoard(model_);
#ifdef __EMSCRIPTEN__
  EM_ASM({ try { localStorage.setItem('breadsim.board', UTF8ToString($0)); } catch (e) {} }, text.c_str());
  const bool written = true;
#else
  const bool written = SaveFileText(slotPath.c_str(), const_cast<char*>(text.c_str()));
#endif
  if (written) toast_.say(TextFormat("Bench saved: %d parts", int(model_.parts().size())));
  else toast_.say(TextFormat("Could not write %s", GetFileName(slotPath.c_str())), kWarn);
}

bool BenchFiles::load(bool quiet) {
  std::string content;
  bool found = false;
#ifdef __EMSCRIPTEN__
  char* text = (char*)EM_ASM_PTR({
    var v = null;
    try { v = localStorage.getItem('breadsim.board'); } catch (e) {}
    return v ? stringToNewUTF8(v) : 0;
  });
  if (text) {
    content = text;
    free(text);
    found = true;
  }
#else
  if (FileExists(slotPath.c_str())) {
    char* text = LoadFileText(slotPath.c_str());
    content = text ? text : "";
    if (text) UnloadFileText(text);
    found = true;
  }
#endif
  if (!found) {
    if (!quiet) toast_.say("Nothing saved yet", kWarn);
    return false;
  }
  return applyBoard(content, "the saved bench");
}
