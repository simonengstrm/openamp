#pragma once
#include <cstddef>
#include <vector>

#include "board/pedal_library.h"
#include "engine/pedal_chain.h"
#include "gui/board_edits.h"
#include "gui/pedal_card.h"
#include "gui/widgets.h"
#include "imgui.h"

namespace amp {

// The pedals in the order of the signal, in as many rows as they need, with cables
// in between. They can be dragged to another place, and new ones dropped between them.
class BoardView {
 public:
  BoardView(PedalChain& chain, const PedalLibrary& library, BoardEdits& edits)
      : chain_(chain), library_(library), edits_(edits) {}

  // Takes up the rest of the window's width.
  void draw(float height, widgets::ControlStyle style);

 private:
  struct Place {
    PedalCard card;
    ImVec2 from;  // on the screen
    ImVec2 to;
  };
  struct Row {
    std::size_t first;  // slot
    std::size_t end;
    float top;
    float bottom;
  };

  void arrange(ImVec2 corner, float width, widgets::ControlStyle style);
  void drawCables(float right) const;
  void drawHint() const;
  void scroll();
  // The drop target that the board is, for pedals from the library and its own.
  void receivePedal();

  PedalChain& chain_;
  const PedalLibrary& library_;
  BoardEdits& edits_;
  std::vector<Place> places_;  // one per slot
  std::vector<Row> rows_;
};

}  // namespace amp
