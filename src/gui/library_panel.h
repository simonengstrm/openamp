#pragma once
#include <cstddef>
#include <vector>

#include "board/pedal_library.h"
#include "engine/pedal_chain.h"
#include "gui/board_edits.h"

namespace amp {

// Every pedal there is, to be dragged onto the board or double-clicked, with advice on
// where it goes. A pedal that is dragged here from the board is taken off it.
class LibraryPanel {
 public:
  LibraryPanel(const PedalLibrary& library, BoardEdits& edits) : library_(library), edits_(edits) {}

  // A double-clicked pedal goes where it usually goes on this board.
  void draw(float width, float height, const PedalChain& board);

 private:
  void drawEntries(const std::vector<PedalLibrary::Entry>& entries, const PedalChain& board);

  const PedalLibrary& library_;
  BoardEdits& edits_;
};

}  // namespace amp
