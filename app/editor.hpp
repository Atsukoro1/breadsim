// What the player is doing to the board: the tool in hand, the hotbar it came
// from, what is selected, and a part being placed or dragged. All changes to
// the board go through here.
#pragma once

#include <array>
#include <optional>
#include <string>
#include <utility>

#include <raylib.h>

#include "bsim/board/board_model.hpp"

enum class Tool { Select, Wire, Erase, Place };

// One hotbar slot: a tool, or a part from the catalog.
struct Slot {
  Tool tool = Tool::Place;
  std::string entry;  // catalog name, when tool == Place
};

class Editor {
 public:
  static constexpr int kSlots = 10;      // keys 1-9 and 0
  static constexpr int kFirstPartSlot = 3;  // the first three hold the hand, the wire and the eraser

  explicit Editor(bsim::BoardModel& model);

  // ---- hotbar ----
  std::array<Slot, kSlots> slots;
  int activeSlot = 0;
  double slotChangedAt = -10.0;

  void selectSlot(int i);
  // Puts a catalog part in the hotbar (in the active slot if that holds a part) and takes it in hand.
  void equip(const std::string& entry);
  std::string slotName(const Slot& s) const;

  // ---- in hand ----
  Tool tool = Tool::Select;
  std::string placing;                 // catalog entry being placed, when tool == Place
  std::optional<bsim::HoleRef> first;  // first leg of the part being placed
  bsim::PartKind placingKind() const;
  bool placingSomething() const { return tool == Tool::Wire || tool == Tool::Place; }
  // What to do next with what is in hand, in a sentence.
  const char* hint() const;

  // ---- selection ----
  int selected = -1;
  const bsim::Part* selectedPart() const { return model_.find(selected); }
  void nudge(int direction);  // [ and ]: a value for most parts, the knob for a potentiometer, the level of a sensor
  void removeSelected();
  // Turns a two-legged part end for end (an LED or diode then faces the other way).
  void flipSelected();
  // Takes another of the selected part in hand, with the same value, colour or program.
  void duplicateSelected();

  // ---- typing a value ----
  // Enter on a resistor, capacitor or potentiometer: what has been typed so far, while typing.
  std::optional<std::string> typing;
  void beginTyping();
  void handleTyping();  // every key is text; Enter sets the value, Esc gives up
  std::optional<double> typedValue() const;

  // ---- switches ----
  // Space works the selected switch, or the first one on the board: a push
  // button is closed while the key is down, any other switch flips on the press.
  void switchKeyDown();
  void switchKeyUp();
  // A press on a push button holds it until release(). False if there is no push button there.
  bool pressButtonAt(const Camera3D& camera, Vector2 mouse);
  void releaseButton();
  bool holdingButton() const { return heldButton_ >= 0; }

  // ---- mouse ----
  // A click on the bench: place, select or erase, depending on the tool.
  void click(const Camera3D& camera, Vector2 mouse);
  // Backs out one step: the half-placed part, then the tool, then the selection.
  // False when there was nothing left to cancel.
  bool cancel();

  // Dragging a part, or one of its legs, to new holes.
  enum class Grip { LegA, LegB, Body };
  int dragId = -1;
  void beginDrag(const Camera3D& camera, Vector2 press);
  // Where the dragged part's legs would go if released at `mouse`.
  std::optional<std::pair<bsim::HoleRef, bsim::HoleRef>> dragTarget(const Camera3D& camera, Vector2 mouse) const;
  void endDrag(const Camera3D& camera, Vector2 mouse);

  // Forgets selection and anything half done, e.g. after the board is replaced.
  void reset();

 private:
  bsim::BoardModel& model_;
  Grip grip_ = Grip::Body;
  Vector2 pressPos_ = {0, 0};
  int heldButton_ = -1;  // push button held by the mouse
  int keyButton_ = -1;   // push button held by Space
  bool isPushButton(const bsim::Part* p) const;
  // What the next part placed takes over from the one it was copied from.
  struct Carry {
    bool active = false;
    double value = 0.0, position = 0.5;
    int color = 0;
    std::string code, pinout;
  } carry_;
  void applyCarry(int id);
};
