#pragma once
#include <cstddef>
#include <string>

#include "board/pedal_library.h"
#include "engine/pedal.h"
#include "gui/board_edits.h"
#include "gui/widgets.h"
#include "imgui.h"

namespace amp {

// The paint on a pedal, which makes it easy to find on a full board.
struct PedalSkin {
  ImU32 body;
  ImU32 text;
  ImU32 value;  // on the knobs
  ImU32 light;
};
PedalSkin skinOf(const std::string& type);

// "auto_wah" is a file; "AUTO WAH" is what is on the box.
std::string labelOf(const std::string& name);

// One pedal on the board, drawn as what it would be on the floor.
class PedalCard {
 public:
  // Not wider than maxWidth. Taller instead, if there are many knobs.
  PedalCard(const Pedal& pedal, widgets::ControlStyle style, float maxWidth);

  ImVec2 size() const { return size_; }

  // Inside the current window, without moving its cursor. Sets a payload of type
  // `slotPayload` when it is dragged.
  void draw(Pedal& pedal, std::size_t slot, ImVec2 corner, const PedalLibrary& library,
            BoardEdits& edits) const;

 private:
  void drawControls(Pedal& pedal, ImVec2 corner, const PedalSkin& skin) const;
  void drawCabinetChoice(const Pedal& pedal, std::size_t slot, ImVec2 corner,
                         const PedalLibrary& library, BoardEdits& edits) const;

  widgets::ControlStyle style_;
  bool isCabinet_;
  bool isLooper_;
  std::size_t columns_;
  std::size_t rows_;
  ImVec2 cell_;
  ImVec2 size_;
};

// How far below the top of a card its jacks are.
inline constexpr float jackHeight = 118.0f;

// What is being dragged. A pedal on the board is its slot (std::size_t), one from
// the library its type (text without a terminator).
inline constexpr const char* slotPayload = "slot";
inline constexpr const char* typePayload = "type";

}  // namespace amp
