#pragma once

#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "bsim/catalog/entry.hpp"
#include "bsim/catalog/spice_models.hpp"

namespace bsim {

// Every part that can be placed, looked up by name.
class Catalog {
 public:
  Catalog();  // starts with the built-in parts (see builtin_parts.cpp)

  const std::vector<CatalogEntry>& entries() const { return entries_; }
  const CatalogEntry* find(std::string_view name) const;  // case-insensitive
  const CatalogEntry& defaultFor(PartKind kind) const;

  // Adds diode and transistor models from SPICE text, e.g. a manufacturer's .lib
  // file. A model whose name is already known replaces that part's parameters.
  // Returns how many models were taken.
  int importSpice(std::string_view text);

  // Adds every diode, LED, Zener, bipolar transistor, MOSFET and JFET from a
  // Qucs / Qucs-S component library file (the "<Qucs Library ...>" format).
  // Returns how many components were taken; other device types are skipped.
  int importQucs(std::string_view text);

 private:
  CatalogEntry* findMutable(std::string_view name);
  CatalogEntry& add(CatalogEntry e);
  // Adds a new part, or updates the electrical model of one already listed
  // (keeping its label, description and leg order). False if it clashes with
  // an existing part of a different kind.
  bool absorb(const CatalogEntry& e);
  void addBuiltInParts();

  std::vector<CatalogEntry> entries_;
  std::unordered_map<std::string, size_t> index_;  // lower-case name -> position
};

}  // namespace bsim
