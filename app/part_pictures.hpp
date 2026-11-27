// Small 3D pictures of the parts, for the hotbar and the inventory. Parts that
// look the same share one picture, so a catalog of thousands needs a few dozen.
#pragma once

#include <functional>
#include <string>
#include <unordered_map>

#include <raylib.h>

#include "bsim/catalog/catalog.hpp"
#include "gfx.hpp"
#include "shapes.hpp"

class PartPictures {
 public:
  explicit PartPictures(gfx::Renderer& g) : g_(g) {}

  // Makes any pictures the catalog still lacks. Call outside BeginDrawing.
  void ensure(const bsim::Catalog& catalog);

  void draw(const bsim::CatalogEntry& entry, Rectangle dest) const { drawKey(lookOf(entry), dest); }
  void drawWire(Rectangle dest) const { drawKey("wire", dest); }
  size_t count() const { return pictures_.size(); }

 private:
  // Parts with the same key are drawn identically.
  static std::string lookOf(const bsim::CatalogEntry& e);
  void render(const std::string& key, float lookAtY, float away, const std::function<void(shapes::Painter&)>& draw);
  void drawKey(const std::string& key, Rectangle dest) const;

  gfx::Renderer& g_;
  std::unordered_map<std::string, RenderTexture2D> pictures_;
  size_t madeForCatalogSize_ = 0;
};
