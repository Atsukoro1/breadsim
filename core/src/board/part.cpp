#include "bsim/board/part.hpp"

namespace bsim {

Reach reachOf(PartKind kind) {
  switch (kind) {
    case PartKind::Wire: return {1.0, 1e9};
    case PartKind::Resistor: return {3.0, 12.0};
    case PartKind::Led: return {1.0, 3.0};
    case PartKind::Capacitor: return {2.0, 12.0};
    case PartKind::Switch: return {2.0, 5.0};
    case PartKind::Diode: return {3.0, 8.0};
    case PartKind::Transistor: return {2.0, 2.0};
    case PartKind::Potentiometer: return {2.0, 2.0};
    case PartKind::RgbLed: return {3.0, 3.0};
    case PartKind::Chip: return {0.0, 1e9};  // fixed by its package, not by reach
    case PartKind::Sounder: return {2.0, 4.0};
    case PartKind::Motor: return {2.0, 4.0};
    case PartKind::Sensor: return {1.0, 6.0};
  }
  return {1.0, 1e9};
}

const CatalogEntry* entryOf(const Catalog& catalog, const Part& part) {
  if (part.kind == PartKind::Wire) return nullptr;
  const CatalogEntry* e = catalog.find(part.model);
  return e ? e : &catalog.defaultFor(part.kind);
}

}  // namespace bsim
