#include "part_pictures.hpp"

#include <raymath.h>

using namespace bsim;

namespace {
constexpr int kPictureSize = 192;  // pixels; drawn smaller, so it stays sharp
}

std::string PartPictures::lookOf(const CatalogEntry& e) {
  const bool marked = e.category == "Zener diodes" || e.category == "Schottky diodes";
  const bool coloured = e.kind == PartKind::Led || e.kind == PartKind::Diode;
  return TextFormat("%d/%d/%d/%06x/%d/%d/%d/%d%d%d/%s", int(e.kind), int(e.device), int(e.isFet() && e.fet.pChannel),
                    coloured ? e.color : 0u, int(marked), int(e.chip), e.kind == PartKind::Chip ? e.pinCount : 0,
                    int(e.momentary), int(e.sounder), int(e.sensor), e.shape.c_str());
}

void PartPictures::render(const std::string& key, float lookAtY, float away, const std::function<void(shapes::Painter&)>& draw) {
  const RenderTexture2D target = LoadRenderTexture(kPictureSize, kPictureSize);
  BeginTextureMode(target);
  ClearBackground(BLANK);
  const Vector3 at = {0.0f, lookAtY, 0.0f};
  const Vector3 from = Vector3Add(at, Vector3Scale(Vector3Normalize({0.45f, 0.55f, 0.75f}), away));
  const Camera3D camera = {from, at, {0, 1, 0}, 30.0f, CAMERA_PERSPECTIVE};
  BeginMode3D(camera);
  g_.begin(camera);
  shapes::Painter painter{g_};
  draw(painter);
  EndMode3D();
  EndTextureMode();
  SetTextureFilter(target.texture, TEXTURE_FILTER_BILINEAR);
  pictures_[key] = target;
}

void PartPictures::ensure(const Catalog& catalog) {
  if (madeForCatalogSize_ == catalog.entries().size()) return;
  madeForCatalogSize_ = catalog.entries().size();

  using P = shapes::Painter;
  // Leg positions for a long part, and for a three-legged one.
  const Vector3 a2 = {-2.2f, 0, 0}, b2 = {2.2f, 0, 0}, a1 = {-1, 0, 0}, m1 = {0, 0, 0}, b1 = {1, 0, 0};
  if (!pictures_.count("wire")) render("wire", 1.2f, 9.5f, [&](P& s) { s.wire(a2, b2, shapes::wireColor(2)); });

  for (const CatalogEntry& e : catalog.entries()) {
    const std::string key = lookOf(e);
    if (pictures_.count(key)) continue;
    if (!e.shape.empty()) {
      // Drawn by shape, whatever the kind. Legs in a row, centred, running left to right.
      std::vector<Vector3> row;
      for (int i = 0; i < e.pins(); ++i) row.push_back({float(i) - (e.pins() - 1) / 2.0f, 0.0f, 0.0f});
      if (e.shape == "servo") render(key, 2.2f, 15.0f, [&](P& s) { s.servo(row, 55.0f); });
      else if (e.shape == "hcsr04") render(key, 2.2f, 17.0f, [&](P& s) { s.ultrasonic(row); });
      else if (e.shape == "lcd") render(key, 4.0f, 36.0f, [&](P& s) { s.lcd(row, true); });
      else if (e.shape == "pir") render(key, 1.3f, 11.0f, [&](P& s) { s.motionSensor(row, false); });
      else if (e.shape == "slide") render(key, 0.8f, 8.0f, [&](P& s) { s.slideSwitch(row, false); });
      else if (e.shape == "tilt") render(key, 1.2f, 7.5f, [&](P& s) { s.tiltSwitch({-1.0f, 0, 0}, {1.0f, 0, 0}, false); });
      else if (e.shape == "joystick") render(key, 1.8f, 15.0f, [&](P& s) { s.joystick(row, 0.5f, false); });
      else if (e.shape == "7805") render(key, 2.0f, 11.0f, [&](P& s) { s.powerTransistor(b1, m1, a1); });
      else if (e.shape == "tmp36") render(key, 1.2f, 7.5f, [&](P& s) { s.transistor(a1, m1, b1); });
      else if (e.shape == "nano") {
        std::vector<Vector3> pins;  // as a chip's: pin 1 front left, the far row back again
        const int half = e.pinCount / 2;
        for (int i = 0; i < e.pinCount; ++i) pins.push_back({(i < half ? i : e.pinCount - 1 - i) - (half - 1) / 2.0f, 0.0f, i < half ? 3.0f : -3.0f});
        render(key, 0.8f, 36.0f, [&](P& s) { s.nano(pins, true, false); });
      }
      if (pictures_.count(key)) continue;
    }
    switch (e.kind) {
      case PartKind::Resistor: render(key, 0.6f, 8.5f, [&](P& s) { s.resistor(a2, b2, e.value); }); break;
      case PartKind::Diode: render(key, 0.6f, 8.5f, [&](P& s) { s.diode(a2, b2, e.color, false); }); break;
      case PartKind::Capacitor: render(key, 1.5f, 8.5f, [&](P& s) { s.capacitor(a1, b1, e.value); }); break;
      case PartKind::Switch:
        render(key, 0.6f, 7.5f, [&](P& s) {
          if (e.momentary) s.pushButton({-1.5f, 0, 0}, {1.5f, 0, 0}, false);
          else s.toggle({-1.5f, 0, 0}, {1.5f, 0, 0}, false);
        });
        break;
      case PartKind::Sounder:
        render(key, 0.9f, 8.5f, [&](P& s) {
          if (e.sounder == CatalogEntry::Sounder::Buzzer) s.buzzer({-1.5f, 0, 0}, {1.5f, 0, 0});
          else s.speaker({-1.5f, 0, 0}, {1.5f, 0, 0});
        });
        break;
      case PartKind::Motor:
        render(key, 1.4f, 9.0f, [&](P& s) { s.motor({-1.5f, 0, 0}, {1.5f, 0, 0}, 0.6f); });
        break;
      case PartKind::Sensor:
        render(key, 0.7f, 6.0f, [&](P& s) {
          if (e.sensor == CatalogEntry::Sensor::Light) s.lightSensor({-1.0f, 0, 0}, {1.0f, 0, 0}, 0.7f);
          else if (e.sensor == CatalogEntry::Sensor::Water) s.waterSensor({-1.0f, 0, 0}, {1.0f, 0, 0}, 0.6f);
          else s.thermistor({-1.0f, 0, 0}, {1.0f, 0, 0}, 0.3f);
        });
        break;
      case PartKind::Potentiometer: render(key, 0.9f, 8.5f, [&](P& s) { s.potentiometer(a1, m1, b1, 0.5f); }); break;
      case PartKind::Led:
        render(key, 1.1f, 6.5f, [&](P& s) {
          s.ledBase({-0.5f, 0, 0}, {0.5f, 0, 0}, e.color, 0.7f, false);
          s.ledLens({-0.5f, 0, 0}, {0.5f, 0, 0}, e.color, 0.7f, false);
        });
        break;
      case PartKind::Transistor:
        if (e.device == CatalogEntry::Device::Mosfet)
          render(key, 2.0f, 11.0f, [&](P& s) { s.powerTransistor(b1, m1, a1); });  // front toward the camera
        else
          render(key, 1.2f, 7.5f, [&](P& s) { s.transistor(a1, m1, b1); });
        break;
      case PartKind::RgbLed:
        render(key, 1.1f, 8.0f, [&](P& s) {
          s.rgbLedBase({{-1.5f, 0, 0}, {-0.5f, 0, 0}, {0.5f, 0, 0}, {1.5f, 0, 0}});
          s.ledLens({-1.5f, 0, 0}, {1.5f, 0, 0}, 0xFFFFFF, 0.5f, false);
        });
        break;
      case PartKind::Chip: {
        // Pin holes as on the board: pin 1 front left, counting right, then back along the far row.
        const int half = e.pinCount / 2;
        const float gap = e.chip == ChipType::SevenSegment ? 6.0f : 3.0f;
        std::vector<Vector3> pins;
        for (int i = 0; i < e.pinCount; ++i)
          pins.push_back({(i < half ? i : e.pinCount - 1 - i) - (half - 1) / 2.0f, 0.0f, i < half ? gap / 2 : -gap / 2});
        const float away = 9.0f + 0.9f * half + (e.chip == ChipType::SevenSegment ? 6.0f : 0.0f);
        if (e.chip == ChipType::SevenSegment)
          render(key, 1.4f, away, [&](P& s) { s.sevenSegment(pins, {1, 1, 1, 1, 1, 1, 1, 0}, e.color); });  // showing 8
        else if (e.chip == ChipType::Relay)
          render(key, 1.2f, away, [&](P& s) { s.relay(pins, false); });
        else if (e.chip == ChipType::BarGraph)
          render(key, 0.8f, away, [&](P& s) { s.barGraph(pins, {1, 1, 1, 1, 1, 1, 0, 0, 0, 0}, e.color); });
        else
          render(key, 0.6f, away, [&](P& s) { s.chip(pins); });
        break;
      }
      case PartKind::Wire: break;
    }
  }
}

void PartPictures::drawKey(const std::string& key, Rectangle dest) const {
  const auto it = pictures_.find(key);
  if (it == pictures_.end()) return;
  const Texture2D& t = it->second.texture;
  DrawTexturePro(t, {0, 0, float(t.width), -float(t.height)}, dest, {0, 0}, 0.0f, WHITE);  // render textures are upside down
}
