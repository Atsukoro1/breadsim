// The program editor for microcontrollers: a text editor over the bench, with
// the chip's status, its pins and what it has printed alongside. The bench
// keeps running underneath, so an uploaded program shows its effect at once.
#pragma once

#include <optional>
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

  void handleKeys();          // typing, cursor keys, shortcuts, selecting with the mouse, the wheel
  void click(Vector2 mouse);  // a click outside the editor closes it
  void draw() const;

  // What typing and pasting both go through: replaces the selection, and can be undone.
  void insert(const std::string& text);
  void undo();
  void redo();
  void selectAll();
  std::string selectedText() const;
  // Selects the next (or previous) place `query` occurs, wrapping round. False if it is nowhere.
  bool find(const std::string& query, bool forward = true);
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
  struct Position {
    int row = 0, column = 0;
    bool operator==(const Position& o) const { return row == o.row && column == o.column; }
    bool operator<(const Position& o) const { return row < o.row || (row == o.row && column < o.column); }
  };
  struct Snapshot {
    std::vector<std::string> lines;
    Position cursor;
  };
  void rawInsert(const std::string& text);
  void remember(bool typing = false);  // call before a change, so it can be undone
  bool hasSelection() const { return anchor_ && !(*anchor_ == Position{row_, column_}); }
  void selection(Position& from, Position& to) const;
  void deleteSelection();
  Position positionAt(Vector2 mouse) const;
  void newLine();
  void erase(bool forward);
  void moveTo(int row, int column, bool extend = false);
  void keepCursorVisible();
  void drawLine(const std::string& text, float x, float y, float size, float advance) const;

  const gfx::Renderer& g_;
  bsim::BoardModel& model_;
  int part_ = -1;
  std::vector<std::string> lines_{""};
  int row_ = 0, column_ = 0;
  int top_ = 0, left_ = 0;  // the first line and column shown
  bool changed_ = false;
  std::optional<Position> anchor_;  // the other end of the selection
  bool dragging_ = false;           // the mouse is selecting
  std::vector<Snapshot> undo_, redo_;
  double lastTyped_ = -10.0;        // typing in quick succession is undone as one change
  bool finding_ = false;            // the find bar is open and takes the typing
  std::string query_;
};
