#include "inventory.hpp"

#include <algorithm>
#include <cmath>
#include <map>

#include "format.hpp"
#include "style.hpp"

using namespace bsim;
using namespace ui;

namespace {

constexpr float kRow = 22.0f, kPad = 8.0f, kFont = 12.0f;
constexpr int kOpenAtStartUpTo = 16;  // categories this small start out showing their parts

bool matches(const CatalogEntry& e, const std::string& needle) {
  for (const std::string* field : {&e.label, &e.description, &e.name, &e.category})
    if (format::lower(*field).find(needle) != std::string::npos) return true;
  return false;
}

}  // namespace

void Inventory::focus(bool on) {
  focused = on;
  if (on)
    while (GetCharPressed() > 0) {}  // the key that got here is not part of the search
}

// ---- filtering --------------------------------------------------------------

void Inventory::rebuild() {
  if (!stale_ && builtCatalogSize_ == catalog_.entries().size() && builtQuery_ == query) return;
  if (builtQuery_ != query) scroll_ = 0.0f;
  stale_ = false;
  builtCatalogSize_ = catalog_.entries().size();
  builtQuery_ = query;

  const std::vector<CatalogEntry>& all = catalog_.entries();
  std::vector<std::string> order;
  std::map<std::string, std::vector<size_t>> byCategory;
  matches_.clear();
  const std::string needle = format::lower(query);
  for (size_t i = 0; i < all.size(); ++i) {
    if (!needle.empty() && !matches(all[i], needle)) continue;
    matches_.push_back(i);
    if (!byCategory.count(all[i].category)) order.push_back(all[i].category);
    byCategory[all[i].category].push_back(i);
  }
  if (!openDefaults_ && !all.empty()) {
    openDefaults_ = true;
    for (const std::string& c : order)
      if (int(byCategory[c].size()) <= kOpenAtStartUpTo) open_.insert(c);
  }

  rows_.clear();
  for (const std::string& c : order) {
    const std::vector<size_t>& parts = byCategory[c];
    rows_.push_back({true, c, 0, int(parts.size())});
    // A search shows what it found; a long category shows only its first matches until it is narrowed further.
    const bool showParts = needle.empty() ? open_.count(c) > 0 : true;
    const size_t limit = needle.empty() ? parts.size() : std::min(parts.size(), size_t(60));
    for (size_t k = 0; showParts && k < limit; ++k) rows_.push_back({false, c, parts[k], 0});
  }
}

const std::vector<size_t>& Inventory::shown() {
  rebuild();
  return matches_;
}

size_t Inventory::countIn(const std::string& category) const {
  size_t n = 0;
  for (const CatalogEntry& e : catalog_.entries()) n += e.category == category;
  return n;
}

// ---- layout -----------------------------------------------------------------

Rectangle Inventory::searchBox() const {
  const Rectangle p = leftPanel();
  return {p.x + kPad, p.y + 24, p.width - 2 * kPad, 24};
}

Rectangle Inventory::listArea() const {
  const Rectangle p = leftPanel();
  return {p.x, p.y + 54, p.width - 1, p.height - 54};
}

Rectangle Inventory::rowRect(int i) const {
  const Rectangle area = listArea();
  return {area.x, area.y + kRow * float(i) - scroll_, area.width, kRow};
}

Rectangle Inventory::rowOf(size_t catalogIndex) {
  rebuild();
  if (query.empty()) {  // make sure its category is showing
    const std::string& category = catalog_.entries()[catalogIndex].category;
    if (!open_.count(category)) {
      open_.insert(category);
      stale_ = true;
      rebuild();
    }
  }
  for (int i = 0; i < int(rows_.size()); ++i) {
    if (rows_[size_t(i)].heading || rows_[size_t(i)].entry != catalogIndex) continue;
    const Rectangle area = listArea();
    const float top = kRow * float(i);
    if (top < scroll_ || top + kRow > scroll_ + area.height) scroll_ = std::max(0.0f, top - area.height / 2);
    return rowRect(i);
  }
  return {};
}

// ---- input ------------------------------------------------------------------

bool Inventory::handleKeys(std::string& chosenPart) {
  for (int c = GetCharPressed(); c > 0; c = GetCharPressed())
    if (c >= 32 && c < 127 && query.size() < 28) query += char(c);
  if ((IsKeyPressed(KEY_BACKSPACE) || IsKeyPressedRepeat(KEY_BACKSPACE)) && !query.empty()) query.pop_back();
  rebuild();
  if ((IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER)) && !matches_.empty() && !query.empty()) {
    chosenPart = catalog_.entries()[matches_.front()].name;
    return true;
  }
  return false;
}

void Inventory::scroll(float wheel) {
  rebuild();
  const float overflow = kRow * float(rows_.size()) - listArea().height;
  scroll_ = std::clamp(scroll_ - wheel * 3.0f * kRow, 0.0f, std::max(0.0f, overflow));
}

Inventory::Click Inventory::click(Vector2 mouse, std::string& chosenPart) {
  rebuild();
  if (CheckCollisionPointRec(mouse, searchBox())) {
    const Rectangle box = searchBox();
    if (!query.empty() && mouse.x > box.x + box.width - 26) query.clear();  // the little cross
    focus(true);
    return Click::Search;
  }
  focused = false;
  if (!CheckCollisionPointRec(mouse, listArea())) return Click::Nothing;
  for (int i = 0; i < int(rows_.size()); ++i) {
    if (!CheckCollisionPointRec(mouse, rowRect(i))) continue;
    const Row& row = rows_[size_t(i)];
    if (!row.heading) {
      chosenPart = catalog_.entries()[row.entry].name;
      return Click::ChosePart;
    }
    if (!query.empty()) return Click::Nothing;  // a search shows every category it found
    if (open_.count(row.category)) open_.erase(row.category);
    else open_.insert(row.category);
    stale_ = true;
    return Click::Category;
  }
  return Click::Nothing;
}

// ---- drawing ----------------------------------------------------------------

void Inventory::draw(const PartPictures& pictures, const std::string& inHand) {
  rebuild();
  const Rectangle p = leftPanel();
  DrawRectangleRec(p, kPanel);
  DrawRectangleRec({p.x + p.width - 1, p.y, 1, p.height}, kPanelEdge);

  g_.text("PARTS", p.x + kPad, p.y + 7, 10, kFaint, true);
  const char* count = query.empty() ? TextFormat("%d", int(catalog_.entries().size()))
                                    : TextFormat("%d of %d", int(matches_.size()), int(catalog_.entries().size()));
  g_.text(count, p.x + p.width - kPad - g_.width(count, 10), p.y + 7, 10, kFaint);

  const Rectangle box = searchBox();
  fillRound(box, 4, {18, 19, 24, 255});
  strokeRound(box, 5, 1.0f, focused ? kAccent : kPanelEdge);
  const std::string typed = g_.fit(query, kFont, box.width - 40);
  if (query.empty() && !focused) g_.text("Search  (Ctrl+F)", box.x + 8, box.y + 5, kFont, {104, 110, 124, 255});
  else g_.text(typed.c_str(), box.x + 8, box.y + 5, kFont, kText);
  if (focused && std::fmod(GetTime(), 1.0) < 0.55) DrawRectangleRec({box.x + 9 + g_.width(typed.c_str(), kFont), box.y + 5, 1.5f, 14}, kAccent);
  if (!query.empty()) g_.text("x", box.x + box.width - 16, box.y + 4, kFont, kFaint, true);

  const Rectangle area = listArea();
  const Vector2 mouse = GetMousePosition();
  const CatalogEntry* hovered = nullptr;
  float hoveredY = 0.0f;
  BeginScissorMode(int(area.x), int(area.y), int(area.width), int(area.height));
  for (int i = 0; i < int(rows_.size()); ++i) {
    const Rectangle r = rowRect(i);
    if (r.y + r.height < area.y) continue;
    if (r.y > area.y + area.height) break;
    const Row& row = rows_[size_t(i)];
    const bool over = CheckCollisionPointRec(mouse, r) && CheckCollisionPointRec(mouse, area);
    if (row.heading) {
      const bool isOpen = !query.empty() || open_.count(row.category) > 0;
      DrawRectangleRec(r, over ? kRaised : Color{32, 34, 41, 255});
      const Vector2 c = {r.x + 12, r.y + r.height / 2};
      if (isOpen) DrawTriangle({c.x - 4, c.y - 2}, {c.x, c.y + 3}, {c.x + 4, c.y - 2}, kFaint);
      else DrawTriangle({c.x - 2, c.y - 4}, {c.x - 2, c.y + 4}, {c.x + 3, c.y}, kFaint);
      g_.text(row.category.c_str(), r.x + 22, r.y + 5, kFont, kText, true);
      const char* n = TextFormat("%d", row.count);
      g_.text(n, r.x + r.width - kPad - g_.width(n, 10), r.y + 6, 10, kFaint);
      continue;
    }
    const CatalogEntry& e = catalog_.entries()[row.entry];
    const bool held = e.name == inHand;
    if (held) DrawRectangleRec(r, {96, 162, 255, 56});
    else if (over) DrawRectangleRec(r, kRaised);
    if (held) DrawRectangleRec({r.x, r.y, 3, r.height}, kAccent);
    if (over) hovered = &e, hoveredY = r.y;
    pictures.draw(e, {r.x + 18, r.y + 1, kRow - 2, kRow - 2});
    const std::string name = g_.fit(e.label, kFont, r.width - 52);
    g_.text(name.c_str(), r.x + 44, r.y + 5, kFont, held ? kText : kDim);
  }
  if (rows_.empty()) g_.text("Nothing matches that.", area.x + kPad, area.y + 6, kFont, kFaint);
  EndScissorMode();

  // Scroll thumb.
  const float content = kRow * float(rows_.size());
  if (content > area.height) {
    const float h = std::max(24.0f, area.height * area.height / content);
    const float y = area.y + (area.height - h) * scroll_ / (content - area.height);
    DrawRectangleRec({area.x + area.width - 4, y, 3, h}, {96, 102, 116, 255});
  }

  // What the hovered part is, beside the panel.
  if (hovered) {
    const std::string name = g_.fit(hovered->label, 13, 380, true), desc = g_.fit(hovered->description, 12, 380);
    const float w = std::max(g_.width(name.c_str(), 13, true), g_.width(desc.c_str(), 12)) + 20;
    const Rectangle tip = {p.x + p.width + 6, std::min(hoveredY - 8, float(GetScreenHeight()) - 60), w, desc.empty() ? 28.0f : 46.0f};
    DrawRectangleRec(tip, {22, 24, 30, 250});
    DrawRectangleLinesEx(tip, 1.0f, kPanelEdge);
    g_.text(name.c_str(), tip.x + 10, tip.y + 7, 13, kText, true);
    g_.text(desc.c_str(), tip.x + 10, tip.y + 26, 12, kDim);
  }
}
