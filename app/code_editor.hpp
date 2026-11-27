// The program editor for microcontrollers: a text editor over the bench, with
// the chip's status, its pins and what it has printed alongside. The bench
// keeps running underneath, so an uploaded program shows its effect at once.
#pragma once

#include <string>
#include <vector>

#include <raylib.h>

#include "bsim/board/board_model.hpp"
#include "gfx.hpp"

class CodeEditor {
 public:
  CodeEditor(const gfx::Renderer& g, bsim::BoardModel& model) : g_(g), model_(model) {}

  bool open = false;
  // Opens on a part's program. Returns false if the part is not a microcontroller.
  bool show(int partId);
  // Closes, uploading the program first if it was changed.
  void close();
  // Gives the chip the program as it stands; the chip starts it from the top.
  void upload();

  void handleKeys();          // typing, cursor keys, shortcuts, the mouse wheel
  void click(Vector2 mouse);  // puts the cursor where the click was
  void draw() const;

  // What typing and pasting both go through.
  void insert(const std::string& text);
  void setText(const std::string& text);
  std::string text() const;
  int part() const { return part_; }

 private:
  struct Layout {
    Rectangle panel, code, side;
    float size, advance, lineHeight;
    int visibleRows;
  };
  Layout layout() const;
  std::string& line() { return lines_[size_t(row_)]; }
  void newLine();
  void erase(bool forward);
  void moveTo(int row, int column);
  void keepCursorVisible();
  void drawLine(const std::string& text, float x, float y, float size, float advance) const;

  const gfx::Renderer& g_;
  bsim::BoardModel& model_;
  int part_ = -1;
  std::vector<std::string> lines_{""};
  int row_ = 0, column_ = 0;
  int top_ = 0, left_ = 0;  // the first line and column shown
  bool changed_ = false;
};
