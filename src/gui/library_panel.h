#pragma once
#include <cstddef>
#include <vector>

#include "board/pedal_library.h"
#include "gui/board_edits.h"

namespace amp {

// Every pedal there is, to be dragged onto the board or double-clicked. A pedal that
// is dragged here from the board is taken off it.
class LibraryPanel {
 public:
  LibraryPanel(const PedalLibrary& library, BoardEdits& edits) : library_(library), edits_(edits) {}

  // boardSize is the number of pedals on the board, where the next one goes.
  void draw(float width, float height, std::size_t boardSize);

 private:
  void drawEntries(const std::vector<PedalLibrary::Entry>& entries, std::size_t boardSize);

  const PedalLibrary& library_;
  BoardEdits& edits_;
};

}  // namespace amp
