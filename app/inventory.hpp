// The parts panel, docked at the left: a search box over a tree of the
// catalog's categories. Clicking a part takes it in hand.
#pragma once

#include <set>
#include <string>
#include <vector>

#include <raylib.h>

#include "bsim/catalog/catalog.hpp"
#include "gfx.hpp"
#include "part_pictures.hpp"

class Inventory {
 public:
  Inventory(const gfx::Renderer& g, const bsim::Catalog& catalog) : g_(g), catalog_(catalog) {}

  bool focused = false;  // the search box has the keyboard
  std::string query;     // whatever has been typed filters the list

  void focus(bool on);
  // Typing while the search box has the keyboard. True if Enter chose the first match, named in `chosenPart`.
  bool handleKeys(std::string& chosenPart);
  void scroll(float wheel);

  // What a click did.
  enum class Click { Nothing, ChosePart, Search, Category };
  Click click(Vector2 mouse, std::string& chosenPart);

  // `inHand` is the catalog name of the part being placed, to mark its row.
  void draw(const PartPictures& pictures, const std::string& inHand);

  // The catalog entries matching the search, as indices into the catalog.
  const std::vector<size_t>& shown();
  size_t countIn(const std::string& category) const;
  // Where a part's row is on screen, opening its category and scrolling to it if need be.
  Rectangle rowOf(size_t catalogIndex);

 private:
  struct Row {
    bool heading = false;
    std::string category;  // for a heading
    size_t entry = 0;      // for a part
    int count = 0;         // for a heading: parts in it
  };
  void rebuild();
  Rectangle searchBox() const;
  Rectangle listArea() const;
  Rectangle rowRect(int i) const;

  const gfx::Renderer& g_;
  const bsim::Catalog& catalog_;
  float scroll_ = 0.0f;

  // Redone only when the catalog, the search or what is open changes.
  std::vector<Row> rows_;
  std::vector<size_t> matches_;
  std::set<std::string> open_;  // the categories showing their parts
  bool openDefaults_ = false;
  bool stale_ = true;
  std::string builtQuery_;
  size_t builtCatalogSize_ = 0;
};
