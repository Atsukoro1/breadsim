#include "editor.hpp"

#include <algorithm>
#include <cmath>

#include "format.hpp"
#include "picking.hpp"

using namespace bsim;

Editor::Editor(BoardModel& model)
    : slots{{{Tool::Select, ""}, {Tool::Wire, ""}, {Tool::Erase, ""}, {Tool::Place, "Resistor"},
             {Tool::Place, "Capacitor"}, {Tool::Place, "LED_RED"}, {Tool::Place, "Switch"},
             {Tool::Place, "Potentiometer"}, {Tool::Place, "2N3904"}, {Tool::Place, "1N4148"}}},
      model_(model) {}

// ---- hotbar -----------------------------------------------------------------

void Editor::selectSlot(int i) {
  activeSlot = std::clamp(i, 0, kSlots - 1);
  tool = slots[activeSlot].tool;
  placing = slots[activeSlot].entry;
  first.reset();
  slotChangedAt = GetTime();
}

void Editor::equip(const std::string& entry) {
  int into = activeSlot;
  if (slots[into].tool != Tool::Place) {
    // A tool is in hand: reuse the slot that already has this part, else the first part slot.
    into = kFirstPartSlot;
    for (int i = kFirstPartSlot; i < kSlots; ++i)
      if (slots[i].entry == entry) into = i;
  }
  slots[into] = {Tool::Place, entry};
  selectSlot(into);
}

std::string Editor::slotName(const Slot& s) const {
  if (s.tool == Tool::Select) return "Hand";
  if (s.tool == Tool::Wire) return "Jumper wire";
  if (s.tool == Tool::Erase) return "Eraser";
  const CatalogEntry* e = model_.catalog().find(s.entry);
  return e ? e->label : s.entry;
}

// ---- in hand ----------------------------------------------------------------

PartKind Editor::placingKind() const {
  if (tool == Tool::Wire) return PartKind::Wire;
  const CatalogEntry* e = model_.catalog().find(placing);
  return e ? e->kind : PartKind::Wire;
}

const char* Editor::hint() const {
  if (tool == Tool::Select && selectedPart() && selectedPart()->kind == PartKind::Chip &&
      model_.entryOf(*selectedPart())->chip == ChipType::Microcontroller)
    return "Press E to read and change its program.  Drag to move it";
  if (tool == Tool::Select)
    return selected >= 0 ? "Drag to move it, or drag one end to move that leg"
                         : "Click a part.  Drag it to move it.  Drag the bench to look around";
  if (tool == Tool::Erase) return "Click a part to remove it";
  if (first) return "Now click the hole for the other end.  Green fits, red does not";
  switch (placingKind()) {
    case PartKind::Led:
    case PartKind::Diode: return "Click the hole for the + leg, then the hole for the - leg";
    case PartKind::Transistor:
    case PartKind::Potentiometer: return "Click the hole for the first leg, then the hole two along for the third";
    case PartKind::RgbLed: return "Click the hole for the R leg, then the hole three along for the B leg";
    case PartKind::Sounder:
    case PartKind::Motor: return "Click the hole for one leg, then one two to four holes away for the other";
    case PartKind::Chip: return "Click a hole.  The chip sits across the gap with pin 1 in that row";
    default: return "Click the hole for one end, then the hole for the other";
  }
}

// ---- selection --------------------------------------------------------------

void Editor::nudge(int direction) {
  const Part* p = selectedPart();
  if (!p) return;
  if (p->kind == PartKind::Potentiometer || p->kind == PartKind::Sensor) {
    model_.setPosition(p->id, p->position + 0.05 * direction);
    return;
  }
  // Step to the neighbouring standard value.
  const std::vector<double> series = format::standardValues(p->kind);
  if (series.empty()) return;
  int nearest = 0;
  for (int i = 1; i < int(series.size()); ++i)
    if (std::fabs(std::log(series[i] / p->value)) < std::fabs(std::log(series[nearest] / p->value))) nearest = i;
  model_.setValue(p->id, series[std::clamp(nearest + direction, 0, int(series.size()) - 1)]);
}

void Editor::removeSelected() {
  model_.remove(selected);
  selected = -1;
}

// ---- switches ---------------------------------------------------------------

bool Editor::isPushButton(const Part* p) const {
  return p && p->kind == PartKind::Switch && model_.entryOf(*p)->momentary;
}

void Editor::switchKeyDown() {
  const Part* sw = selectedPart();
  if (!sw || sw->kind != PartKind::Switch) {
    sw = nullptr;
    for (const Part& p : model_.parts())
      if (p.kind == PartKind::Switch) {
        sw = &p;
        break;
      }
  }
  if (!sw) return;
  if (isPushButton(sw)) {
    keyButton_ = sw->id;
    model_.setClosed(sw->id, true);
  } else {
    model_.setClosed(sw->id, !sw->closed);
  }
}

void Editor::switchKeyUp() {
  if (keyButton_ >= 0) model_.setClosed(keyButton_, false);
  keyButton_ = -1;
}

bool Editor::pressButtonAt(const Camera3D& camera, Vector2 mouse) {
  const Part* p = model_.find(pick::hitAt(model_, camera, mouse).id);
  if (!isPushButton(p)) return false;
  heldButton_ = selected = p->id;
  model_.setClosed(p->id, true);
  return true;
}

void Editor::releaseButton() {
  if (heldButton_ >= 0) model_.setClosed(heldButton_, false);
  heldButton_ = -1;
}

// ---- mouse ------------------------------------------------------------------

void Editor::click(const Camera3D& camera, Vector2 mouse) {
  if (tool == Tool::Erase) {
    const int id = pick::hitAt(model_, camera, mouse).id;
    if (id == selected) selected = -1;
    model_.remove(id);
    return;
  }
  if (tool == Tool::Select) {
    selected = pick::hitAt(model_, camera, mouse).id;
    // Clicking a switch flips it. (A push button is worked by holding, not clicking.)
    if (const Part* p = selectedPart(); p && p->kind == PartKind::Switch && !isPushButton(p)) model_.setClosed(p->id, !p->closed);
    return;
  }
  const auto hole = pick::holeAt(model_, camera, mouse);
  if (!hole) return;
  // A chip goes down with one click: it sits across the gap, pin 1 in the clicked row.
  if (tool == Tool::Place)
    if (const auto ends = model_.chipEnds(placing, *hole)) {
      if (const int id = model_.place(placing, ends->first, ends->second); id >= 0) selected = id;
      return;
    }
  // Anything else: the first click picks one end, the second the other.
  if (!model_.isFree(*hole)) return;
  if (!first) {
    first = hole;
    return;
  }
  const int id = tool == Tool::Wire ? model_.place(PartKind::Wire, *first, *hole) : model_.place(placing, *first, *hole);
  if (id >= 0) {
    selected = id;
    first.reset();
  }
}

bool Editor::cancel() {
  if (first) first.reset();
  else if (tool != Tool::Select) selectSlot(0);
  else if (selected >= 0) selected = -1;
  else return false;
  return true;
}

void Editor::beginDrag(const Camera3D& camera, Vector2 press) {
  const pick::Hit hit = pick::hitAt(model_, camera, press);
  dragId = hit.id;
  const Part* p = model_.find(dragId);
  const bool rigid = p && p->pins.size() > 2;  // more than two legs move together
  grip_ = rigid ? Grip::Body : hit.t < 0.2f ? Grip::LegA : hit.t > 0.8f ? Grip::LegB : Grip::Body;
  pressPos_ = press;
}

std::optional<std::pair<HoleRef, HoleRef>> Editor::dragTarget(const Camera3D& camera, Vector2 mouse) const {
  const Part* p = model_.find(dragId);
  if (!p) return std::nullopt;
  if (grip_ != Grip::Body) {
    const auto hole = pick::holeAt(model_, camera, mouse);
    if (!hole) return std::nullopt;
    return grip_ == Grip::LegA ? std::pair{*hole, p->b} : std::pair{p->a, *hole};
  }
  // The whole part: shift both legs by how far the mouse moved across the board.
  const auto from = pick::planeAt(camera, pressPos_), to = pick::planeAt(camera, mouse);
  if (!from || !to) return std::nullopt;
  const float dx = to->x - from->x, dz = to->y - from->y;
  const auto a = model_.holeNear(BoardModel::x(p->a) + dx, BoardModel::z(p->a) + dz);
  const auto b = model_.holeNear(BoardModel::x(p->b) + dx, BoardModel::z(p->b) + dz);
  if (!a || !b) return std::nullopt;
  return std::pair{*a, *b};
}

void Editor::endDrag(const Camera3D& camera, Vector2 mouse) {
  if (const auto to = dragTarget(camera, mouse); to && model_.move(dragId, to->first, to->second)) selected = dragId;
  dragId = -1;
}

void Editor::reset() {
  selected = -1;
  dragId = -1;
  heldButton_ = keyButton_ = -1;
  first.reset();
}
