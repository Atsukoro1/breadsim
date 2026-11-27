#include "bsim/catalog/catalog.hpp"

#include <algorithm>
#include <cmath>

#include "text_util.hpp"

namespace bsim {

Catalog::Catalog() { addBuiltInParts(); }

CatalogEntry& Catalog::add(CatalogEntry e) {
  index_[text::lower(e.name)] = entries_.size();
  entries_.push_back(std::move(e));
  return entries_.back();
}

const CatalogEntry* Catalog::find(std::string_view name) const {
  const auto it = index_.find(text::lower(name));
  return it == index_.end() ? nullptr : &entries_[it->second];
}

CatalogEntry* Catalog::findMutable(std::string_view name) {
  return const_cast<CatalogEntry*>(find(name));
}

const CatalogEntry& Catalog::defaultFor(PartKind kind) const {
  for (const CatalogEntry& e : entries_)
    if (e.kind == kind) return e;
  return entries_.front();
}

namespace {
// Photoresistor: a megohm in the dark, a kilohm in bright light, a straight line on a log scale between.
constexpr double kDarkOhms = 1e6, kBrightOhms = 1e3;
// NTC thermistor: 10 k at 25 C, B = 3950. The level 0..1 spans -10 C to 100 C.
constexpr double kNominalOhms = 10e3, kBeta = 3950.0, kColdest = -10.0, kHottest = 100.0;
double celsius(double level) { return kColdest + (kHottest - kColdest) * level; }
// Water probe: two bare tracks. Dry, almost nothing passes; under water, about ten kilohms.
constexpr double kDryOhms = 10e6, kWetOhms = 10e3;
}  // namespace

// An ultrasonic sensor sees from 2 cm to 4 m: equal steps of the level are equal ratios of distance.
double CatalogEntry::distanceCm(double level) { return 2.0 * std::pow(200.0, std::clamp(level, 0.0, 1.0)); }
// A TMP36 on a bench: -10 C to 60 C.
double CatalogEntry::temperatureC(double level) { return -10.0 + 70.0 * std::clamp(level, 0.0, 1.0); }

double CatalogEntry::sensorOhms(double level) const {
  level = std::clamp(level, 0.0, 1.0);
  if (sensor == Sensor::Light) return kDarkOhms * std::pow(kBrightOhms / kDarkOhms, level);
  if (sensor == Sensor::Heat) return kNominalOhms * std::exp(kBeta * (1.0 / (celsius(level) + 273.15) - 1.0 / 298.15));
  if (sensor == Sensor::Water) return kDryOhms * std::pow(kWetOhms / kDryOhms, level);
  if (isModule()) return 0.0;  // not a resistor at all
  return value;
}

std::string CatalogEntry::sensorReading(double level) const {
  level = std::clamp(level, 0.0, 1.0);
  if (sensor == Sensor::Light) return "light " + std::to_string(int(std::lround(level * 100))) + " %";
  if (sensor == Sensor::Heat) return std::to_string(int(std::lround(celsius(level)))) + " C";
  if (sensor == Sensor::Water) return level < 0.025 ? "dry" : "wet " + std::to_string(int(std::lround(level * 100))) + " %";
  if (sensor == Sensor::Distance) return std::to_string(int(std::lround(distanceCm(level)))) + " cm";
  if (sensor == Sensor::Temperature) return std::to_string(int(std::lround(temperatureC(level)))) + " C";
  if (sensor == Sensor::Joystick) return "X " + std::to_string(int(std::lround(level * 100))) + " %";
  return "";
}

bool Catalog::absorb(const CatalogEntry& made) {
  CatalogEntry* existing = findMutable(made.name);
  if (!existing) {
    add(made);
    return true;
  }
  const bool transistor = made.kind == PartKind::Transistor;
  if ((existing->kind == PartKind::Transistor) != transistor) return false;
  if (!transistor) {
    existing->diode = made.diode;
    existing->zener = made.zener;
    existing->zenerVolts = made.zenerVolts;
    return true;
  }
  if (existing->device != made.device) return false;
  if (made.device != CatalogEntry::Device::Bjt) existing->fet = made.fet;
  else if (existing->bjt.pnp == made.bjt.pnp) existing->bjt = made.bjt;
  return true;
}

}  // namespace bsim
