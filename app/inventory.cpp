#include "inventory.hpp"

#include <algorithm>
#include <cmath>

#include "format.hpp"
#include "style.hpp"

using namespace bsim;
using namespace ui;

namespace {

constexpr float kTile = 104.0f, kTileGap = 8.0f, kNameStrip = 26.0f;  // a tile is a picture with a name under it
constexpr float kRowPitch = kTile + kNameStrip + kTileGap;

const char* tabLabel(const std::string& category) {
  if (category == "Schottky diodes") return "Schottky";
  if (category == "Zener diodes") return "Zener";
  if (category == "NPN transistors") return "NPN";
  if (category == "PNP transistors") return "PNP";
  return category.c_str();
}

bool matches(const CatalogEntry& e, const std::string& needle) {
  for (const std::string* field : {&e.label, &e.description, &e.name, &e.category})
    if (format::lower(*field).find(needle) != std::string::npos) return true;
  return false;
}

}  // namespace

void Inventory::setOpen(bool isOpen) {
  open = isOpen;
  if (isOpen) {
    while (GetCharPressed() > 0) {}  // the key that opened it is not part of the search
  } else {
    query.clear();
  }
}

// ---- filtering --------------------------------------------------------------

void Inventory::refilter() {
  if (filteredCatalogSize_ == catalog_.entries().size() && filteredQuery_ == query && filteredCategory_ == category) return;
  filteredCatalogSize_ = catalog_.entries().size();
  filteredQuery_ = query;
  filteredCategory_ = category;
  rows_.clear();
  categories_ = {"All"};
  const std::string needle = format::lower(query);
  for (size_t i = 0; i < catalog_.entries().size(); ++i) {
    const CatalogEntry& e = catalog_.entries()[i];
    if (std::find(categories_.begin(), categories_.end(), e.category) == categories_.end()) categories_.push_back(e.category);
    if (category != "All" && e.category != category) continue;
    if (!needle.empty() && !matches(e, needle)) continue;
    rows_.push_back(i);
  }
  scroll_ = 0.0f;
}

const std::vector<size_t>& Inventory::shown() {
  refilter();
  return rows_;
}

// ---- layout -----------------------------------------------------------------

Rectangle Inventory::window() const {
  const float W = float(GetScreenWidth()), H = float(GetScreenHeight());
  const float w = std::min(1000.0f, W - 80.0f), h = std::min(600.0f, H - 190.0f);
  return {(W - w) / 2, (H - 110.0f - h) / 2, w, h};  // centred in the space above the hotbar
}

std::vector<Inventory::Tab> Inventory::tabs() const {
  std::vector<Tab> out;
  const Rectangle win = window();
  float x = win.x + 18, y = win.y + 62;
  for (const std::string& c : categories_) {
    const float w = g_.width(tabLabel(c), 15, true) + 26.0f;
    if (x + w > win.x + win.width - 18) {  // next row
      x = win.x + 18;
      y += 38;
    }
    out.push_back({c, {x, y, w, 32}});
    x += w + 6;
  }
  return out;
}

Rectangle Inventory::gridArea() const {
  const Rectangle win = window();
  const std::vector<Tab> t = tabs();
  const float top = (t.empty() ? win.y + 62 : t.back().r.y) + 46;
  return {win.x + 18, top, win.width - 36, win.y + win.height - top - 18};
}

int Inventory::columns() const { return std::max(1, int((gridArea().width + kTileGap) / (kTile + kTileGap))); }

Rectangle Inventory::tileRect(int i) const {
  const Rectangle area = gridArea();
  const int cols = columns();
  const float left = area.x + (area.width - (cols * (kTile + kTileGap) - kTileGap)) / 2;
  return {left + (i % cols) * (kTile + kTileGap), area.y + (i / cols) * kRowPitch - scroll_, kTile, kTile + kNameStrip};
}

float Inventory::contentHeight() const {
  const int rows = (int(rows_.size()) + columns() - 1) / columns();
  return rows * kRowPitch;
}

// ---- input ------------------------------------------------------------------

void Inventory::handleKeys() {
  for (int c = GetCharPressed(); c > 0; c = GetCharPressed())
    if (c >= 32 && c < 127 && query.size() < 28) query += char(c);
  if ((IsKeyPressed(KEY_BACKSPACE) || IsKeyPressedRepeat(KEY_BACKSPACE)) && !query.empty()) query.pop_back();

  refilter();
  const float overflow = contentHeight() - gridArea().height;
  scroll_ = std::clamp(scroll_ - GetMouseWheelMove() * 110.0f, 0.0f, std::max(0.0f, overflow));
}

Inventory::Click Inventory::click(Vector2 mouse, std::string& chosenPart) {
  if (!CheckCollisionPointRec(mouse, window())) return Click::Outside;
  refilter();
  for (const Tab& t : tabs())
    if (CheckCollisionPointRec(mouse, t.r)) {
      category = t.category;
      return Click::ChoseTab;
    }
  if (CheckCollisionPointRec(mouse, gridArea()))
    for (int i = 0; i < int(rows_.size()); ++i)
      if (CheckCollisionPointRec(mouse, tileRect(i))) {
        chosenPart = catalog_.entries()[rows_[i]].name;
        return Click::ChosePart;
      }
  return Click::Nothing;
}

// ---- drawing ----------------------------------------------------------------

void Inventory::draw(const PartPictures& pictures, const std::array<Slot, Editor::kSlots>& equipped) {
  if (!open) return;
  refilter();
  const float W = float(GetScreenWidth()), H = float(GetScreenHeight());
  DrawRectangle(0, 0, GetScreenWidth(), GetScreenHeight(), {0, 0, 0, 150});
  const Rectangle win = window();
  fillRound({win.x + 4, win.y + 8, win.width, win.height}, 16, {0, 0, 0, 130});
  fillRound(win, 16, {24, 26, 34, 248});
  strokeRound(win, 16, 3.0f, kSlotEdge);

  // Title, count and search box.
  g_.text("Parts", win.x + 22, win.y + 16, 28, kText, true);
  const char* count = TextFormat("%d of %d", int(rows_.size()), int(catalog_.entries().size()));
  g_.text(count, win.x + 34 + g_.width("Parts", 28, true), win.y + 28, 14, kDim);
  const float findW = std::min(300.0f, win.width - 300.0f);
  const Rectangle find = {win.x + win.width - findW - 20, win.y + 16, findW, 34};
  fillRound(find, 8, {12, 13, 18, 255});
  strokeRound(find, 8, 2.0f, query.empty() ? kSlotEdge : kGold);
  const std::string typed = g_.fit(query, 15, find.width - 30, true);
  if (query.empty()) g_.text("Type to search", find.x + 12, find.y + 9, 15, {120, 126, 140, 255});
  else g_.text(typed.c_str(), find.x + 12, find.y + 9, 15, kText, true);
  if (std::fmod(GetTime(), 1.0) < 0.55)  // caret
    DrawRectangleRec({find.x + 13 + (query.empty() ? 0.0f : g_.width(typed.c_str(), 15, true)), find.y + 8, 2, 18}, kGold);

  for (const Tab& t : tabs()) {
    const bool on = t.category == category;
    fillRound(t.r, 8, on ? kGold : hot(t.r) ? Color{62, 66, 80, 255} : Color{40, 43, 54, 255});
    g_.text(tabLabel(t.category), t.r.x + 13, t.r.y + 8, 15, on ? Color{24, 22, 14, 255} : kText, true);
  }

  // The grid of tiles.
  const Rectangle area = gridArea();
  const CatalogEntry* hovered = nullptr;
  BeginScissorMode(int(area.x), int(area.y), int(area.width), int(area.height));
  for (int i = 0; i < int(rows_.size()); ++i) {
    const Rectangle r = tileRect(i);
    if (r.y + r.height < area.y) continue;
    if (r.y > area.y + area.height) break;
    const CatalogEntry& e = catalog_.entries()[rows_[i]];
    const bool over = hot(r) && hot(area);
    if (over) hovered = &e;
    const bool inHotbar = std::any_of(equipped.begin(), equipped.end(), [&](const Slot& s) { return s.tool == Tool::Place && s.entry == e.name; });
    fillRound(r, 10, over ? Color{52, 55, 68, 255} : Color{34, 36, 46, 255});
    strokeRound(r, 10, over ? 3.0f : 2.0f, over ? kGold : inHotbar ? Color{150, 132, 70, 255} : Color{60, 64, 78, 255});
    pictures.draw(e, {r.x + 10, r.y + 4, r.width - 20, r.width - 20});
    const std::string name = g_.fit(e.label, 13, r.width - 12, true);
    g_.text(name.c_str(), r.x + (r.width - g_.width(name.c_str(), 13, true)) / 2, r.y + r.height - 24, 13, kText, true);
  }
  if (rows_.empty()) g_.text("Nothing matches that.", area.x + 8, area.y + 8, 16, kDim);
  EndScissorMode();

  // Scroll thumb.
  const float content = contentHeight();
  if (content > area.height) {
    const float h = std::max(30.0f, area.height * area.height / content);
    const float y = area.y + (area.height - h) * scroll_ / (content - area.height);
    fillRound({win.x + win.width - 12, y, 6, h}, 3, {120, 126, 140, 255});
  }

  // What the hovered part is.
  if (hovered) {
    const Vector2 m = GetMousePosition();
    const std::string desc = g_.fit(hovered->description, 13, 420), name = g_.fit(hovered->label, 15, 420, true);
    const float w = std::max(g_.width(name.c_str(), 15, true), g_.width(desc.c_str(), 13)) + 24;
    const Rectangle tip = {std::min(m.x + 18, W - w - 8), std::min(m.y + 18, H - 58), w, 50};
    fillRound(tip, 8, {12, 13, 18, 250});
    strokeRound(tip, 8, 2.0f, kGold);
    g_.text(name.c_str(), tip.x + 12, tip.y + 8, 15, kText, true);
    g_.text(desc.c_str(), tip.x + 12, tip.y + 29, 13, kDim);
  }
}
