// The full parts inventory: a window with category tabs, a search box and a
// grid of part tiles. Opens over the bench; picking a tile hands the part back.
#pragma once

#include <array>
#include <string>
#include <vector>

#include <raylib.h>

#include "bsim/catalog/catalog.hpp"
#include "editor.hpp"
#include "gfx.hpp"
#include "part_pictures.hpp"

class Inventory {
 public:
  Inventory(const gfx::Renderer& g, const bsim::Catalog& catalog) : g_(g), catalog_(catalog) {}

  bool open = false;
  std::string query;             // whatever has been typed filters the grid
  std::string category = "All";

  void setOpen(bool isOpen);
  // Typing and scrolling while open. Call once per frame.
  void handleKeys();

  // What a click did.
  enum class Click { Nothing, ChoseTab, ChosePart, Outside };
  Click click(Vector2 mouse, std::string& chosenPart);

  // `equipped` highlights the parts already in the hotbar.
  void draw(const PartPictures& pictures, const std::array<Slot, Editor::kSlots>& equipped);

  // The catalog entries currently shown, as indices into the catalog.
  const std::vector<size_t>& shown();
  Rectangle tileRect(int i) const;  // where the i-th shown part is on screen

 private:
  struct Tab {
    std::string category;
    Rectangle r;
  };
  void refilter();
  Rectangle window() const;
  std::vector<Tab> tabs() const;
  Rectangle gridArea() const;
  int columns() const;
  float contentHeight() const;

  const gfx::Renderer& g_;
  const bsim::Catalog& catalog_;
  float scroll_ = 0.0f;

  // The filter result, redone only when its inputs change.
  std::vector<size_t> rows_;
  std::vector<std::string> categories_{"All"};
  std::string filteredQuery_, filteredCategory_;
  size_t filteredCatalogSize_ = 0;
};
