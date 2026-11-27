#include "pause_menu.hpp"

#include <algorithm>
#include <string>

#include "bsim/board/examples.hpp"
#include "style.hpp"

using namespace ui;

std::vector<PauseMenu::Item> PauseMenu::items(bool showCurrent) const {
  std::vector<Item> list;
  if (showingExamples) {
    const std::vector<bsim::Example>& all = bsim::examples();
    for (int i = 0; i < int(all.size()); ++i) list.push_back({all[i].title, "", Action::LoadExample, i, all[i].summary});
    list.push_back({"Back", "Esc", Action::ShowMain});
    return list;
  }
  list = {{"Resume", "Esc", Action::Resume},
          {"Save bench", "F5", Action::Save},
          {"Load bench", "F9", Action::Load},
          {"Examples", ">", Action::ShowExamples},
          {"Clear the bench", "", Action::ClearBench},
          {showCurrent ? "Current flow: on" : "Current flow: off", "C", Action::ToggleCurrent}};
#ifndef __EMSCRIPTEN__
  list.push_back({"Quit", "", Action::Quit});  // a browser tab is closed, not quit
#endif
  return list;
}

Rectangle PauseMenu::rect(int i, int count) const {
  const float W = float(GetScreenWidth()), H = float(GetScreenHeight());
  // Buttons shrink a little rather than run off a short window.
  const float w = 360.0f, gap = 8.0f, h = std::min(48.0f, (H - 200.0f) / count - gap);
  const float total = count * h + (count - 1) * gap;
  return {(W - w) / 2, (H - total) / 2 + 30.0f + i * (h + gap), w, h};
}

PauseMenu::Choice PauseMenu::click(Vector2 mouse) const {
  const std::vector<Item> list = items(true);
  for (int i = 0; i < int(list.size()); ++i)
    if (CheckCollisionPointRec(mouse, rect(i, int(list.size())))) return {list[i].action, list[i].example};
  return {};
}

void PauseMenu::draw(bool showCurrent) const {
  if (!open) return;
  const float W = float(GetScreenWidth());
  DrawRectangle(0, 0, GetScreenWidth(), GetScreenHeight(), {0, 0, 0, 170});
  const std::vector<Item> list = items(showCurrent);
  const Rectangle top = rect(0, int(list.size()));
  g_.text("breadsim", (W - g_.width("breadsim", 44, true)) / 2, top.y - 86, 44, kText, true);
  const char* subtitle = showingExamples ? "examples" : "paused";
  g_.text(subtitle, (W - g_.width(subtitle, 15)) / 2, top.y - 36, 15, kDim);
  const char* hovered = "";
  for (int i = 0; i < int(list.size()); ++i) {
    const Rectangle r = rect(i, int(list.size()));
    const bool over = hot(r);
    fillRound({r.x + 2, r.y + 4, r.width, r.height}, 12, {0, 0, 0, 120});
    fillRound(r, 12, over ? Color{58, 61, 76, 255} : Color{30, 32, 42, 250});
    strokeRound(r, 12, over ? 3.0f : 2.0f, over ? kGold : kSlotEdge);
    g_.text(list[i].label, r.x + 22, r.y + (r.height - 18) / 2, 18, kText, true);
    g_.text(list[i].key, r.x + r.width - 20 - g_.width(list[i].key, 14, true), r.y + (r.height - 14) / 2, 14, kDim, true);
    if (over) hovered = list[i].summary;
  }
  // What the hovered example shows, under the list.
  const Rectangle last = rect(int(list.size()) - 1, int(list.size()));
  const std::string summary = g_.fit(hovered, 15, W - 60);
  g_.text(summary.c_str(), (W - g_.width(summary.c_str(), 15)) / 2, last.y + last.height + 18, 15, kText);
}
