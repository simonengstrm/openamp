#include "board_view.h"

#include <algorithm>
#include <numbers>
#include <optional>
#include <string>

#include "theme.h"

namespace amp {

namespace {

// Room for the cables.
constexpr float sideMargin = 36.0f;
constexpr float topMargin = 18.0f;
constexpr float cardGap = 32.0f;
constexpr float rowGap = 38.0f;

constexpr float cableWidth = 5.0f;
constexpr ImU32 cableColor = IM_COL32(66, 70, 80, 255);
constexpr ImU32 cableLight = IM_COL32(104, 109, 121, 255);
constexpr ImU32 plugColor = IM_COL32(158, 160, 166, 255);

// The slot of the pedal that is on its way to another place.
std::optional<std::size_t> draggedSlot() {
  const ImGuiPayload* payload = ImGui::GetDragDropPayload();
  if (!payload || !payload->IsDataType(slotPayload)) return std::nullopt;
  return *static_cast<const std::size_t*>(payload->Data);
}

// Draws what `path` describes, twice: the cable and the light on it.
template <typename Path>
void drawCable(Path&& path) {
  ImDrawList* draw = ImGui::GetWindowDrawList();
  path(draw, 0.0f);
  draw->PathStroke(cableColor, ImDrawFlags_None, cableWidth);
  path(draw, -1.0f);
  draw->PathStroke(cableLight, ImDrawFlags_None, 1.2f);
}

void drawPlug(ImVec2 at, float direction) {
  const float outside = at.x + 10.0f * direction;
  ImGui::GetWindowDrawList()->AddRectFilled({std::min(at.x, outside), at.y - 5.0f},
                                            {std::max(at.x, outside), at.y + 5.0f}, plugColor,
                                            2.0f);
}

void drawStraight(ImVec2 from, float toX) {
  drawCable([&](ImDrawList* draw, float shift) {
    draw->PathLineTo({from.x, from.y + shift});
    draw->PathLineTo({toX, from.y + shift});
  });
}

// Out of the right end of a row, through the space below it, and in on the left.
void drawReturn(ImVec2 from, float betweenY, ImVec2 to) {
  constexpr float pi = std::numbers::pi_v<float>;
  constexpr float bend = 11.0f;
  const float right = from.x + 0.5f * sideMargin;
  const float left = to.x - 0.5f * sideMargin;
  drawCable([&](ImDrawList* draw, float shift) {
    draw->PathLineTo({from.x, from.y + shift});
    draw->PathArcTo({right - bend, from.y + bend}, bend - shift, -0.5f * pi, 0.0f);
    draw->PathArcTo({right - bend, betweenY - bend}, bend - shift, 0.0f, 0.5f * pi);
    draw->PathArcTo({left + bend, betweenY + bend}, bend + shift, 1.5f * pi, pi);
    draw->PathArcTo({left + bend, to.y - bend}, bend + shift, pi, 0.5f * pi);
    draw->PathLineTo({to.x, to.y - shift});
  });
}

}  // namespace

void BoardView::draw(float height, widgets::ControlStyle style) {
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0, 0});
  ImGui::PushStyleColor(ImGuiCol_ChildBg, theme::mix(theme::background, theme::panel, 0.55f));
  ImGui::BeginChild("pedals", {0, height}, ImGuiChildFlags_Borders);
  ImGui::PopStyleColor();
  ImGui::PopStyleVar();

  const ImVec2 corner = ImGui::GetCursorScreenPos();
  const float width = ImGui::GetContentRegionAvail().x;
  arrange(corner, width, style);
  if (places_.empty()) {
    drawHint();
  } else {
    drawCables(corner.x + width);
    const std::optional<std::size_t> dragged = draggedSlot();
    for (std::size_t slot = 0; slot < places_.size(); slot++) {
      const bool isDragged = dragged == slot;
      if (isDragged) ImGui::PushStyleVar(ImGuiStyleVar_Alpha, 0.35f);
      places_[slot].card.draw(chain_.at(slot), slot, places_[slot].from, library_, edits_);
      if (isDragged) ImGui::PopStyleVar();
    }
    // Some air below the last row, which counts when scrolling.
    ImGui::SetCursorScreenPos({corner.x, rows_.back().bottom});
    ImGui::Dummy({1.0f, topMargin + 6.0f});
  }
  scroll();
  ImGui::EndChild();
  receivePedal();

  // Not part of the card, which may have scrolled out of sight by now.
  if (const std::optional<std::size_t> slot = draggedSlot(); slot && *slot < chain_.size()) {
    ImGui::SetTooltip("%s", chain_.at(*slot).name().c_str());
  }
}

void BoardView::arrange(ImVec2 corner, float width, widgets::ControlStyle style) {
  places_.clear();
  rows_.clear();
  const float left = corner.x + sideMargin;
  const float right = corner.x + width - sideMargin;
  ImVec2 next{left, corner.y + topMargin};
  for (std::size_t slot = 0; slot < chain_.size(); slot++) {
    const PedalCard card(chain_.at(slot), style, right - left);
    const ImVec2 size = card.size();
    if (rows_.empty()) {
      rows_.push_back({slot, slot, next.y, next.y});
    } else if (next.x + size.x > right) {
      next = {left, rows_.back().bottom + rowGap};
      rows_.push_back({slot, slot, next.y, next.y});
    }
    places_.push_back({card, next, {next.x + size.x, next.y + size.y}});
    rows_.back().end = slot + 1;
    rows_.back().bottom = std::max(rows_.back().bottom, next.y + size.y);
    next.x += size.x + cardGap;
  }
}

void BoardView::drawCables(float right) const {
  const auto input = [&](std::size_t slot) {
    return ImVec2{places_[slot].from.x, places_[slot].from.y + jackHeight};
  };
  const auto output = [&](std::size_t slot) {
    return ImVec2{places_[slot].to.x, places_[slot].from.y + jackHeight};
  };
  const theme::TextStyle label{
      .font = theme::fonts().display, .size = 14.0f, .color = theme::dimText};
  const ImVec2 start = input(0);
  drawStraight({start.x - sideMargin, start.y}, start.x);
  theme::drawText({start.x - 0.5f * sideMargin - 3.0f, start.y + 9.0f}, "IN", label,
                  theme::Align::center);

  for (std::size_t row = 0; row < rows_.size(); row++) {
    for (std::size_t slot = rows_[row].first; slot < rows_[row].end; slot++) {
      drawPlug(input(slot), -1.0f);
      drawPlug(output(slot), 1.0f);
      if (slot + 1 < rows_[row].end) drawStraight(output(slot), input(slot + 1).x);
    }
    if (row + 1 < rows_.size()) {
      drawReturn(output(rows_[row].end - 1), rows_[row].bottom + 0.5f * rowGap + 4.0f,
                 input(rows_[row + 1].first));
    }
  }

  const ImVec2 last = output(places_.size() - 1);
  drawStraight(last, right);
  theme::drawText({last.x + 0.5f * sideMargin + 3.0f, last.y + 9.0f}, "OUT", label,
                  theme::Align::center);
}

void BoardView::drawHint() const {
  const ImVec2 from = ImGui::GetWindowPos();
  const ImVec2 size = ImGui::GetWindowSize();
  const ImVec2 center{from.x + 0.5f * size.x, from.y + 0.45f * size.y};
  theme::drawText({center.x, center.y - 30.0f}, "AN EMPTY BOARD PWND",
                  {.font = theme::fonts().display, .size = 28.0f}, theme::Align::center);
  theme::drawText({center.x, center.y + 8.0f}, "Drag a pedal here from the library",
                  {.size = 18.0f, .color = theme::dimText}, theme::Align::center);
}

void BoardView::scroll() {
  const ImVec2 from = ImGui::GetWindowPos();
  const ImVec2 to{from.x + ImGui::GetWindowWidth(), from.y + ImGui::GetWindowHeight()};
  if (const std::optional<std::size_t> added = edits_.takeAdded();
      added && *added < places_.size()) {
    const Place& place = places_[*added];
    if (place.from.y < from.y)
      ImGui::SetScrollY(ImGui::GetScrollY() + place.from.y - from.y - topMargin);
    if (place.to.y > to.y) ImGui::SetScrollY(ImGui::GetScrollY() + place.to.y - to.y + topMargin);
  }

  // Dragging something to the edge gets to the rows beyond it.
  if (!ImGui::GetDragDropPayload()) return;
  const ImVec2 mouse = ImGui::GetMousePos();
  constexpr float edge = 50.0f;
  const float step = 700.0f * ImGui::GetIO().DeltaTime;
  if (mouse.x < from.x || mouse.x >= to.x || mouse.y < from.y || mouse.y >= to.y) return;
  if (mouse.y < from.y + edge) ImGui::SetScrollY(std::max(0.0f, ImGui::GetScrollY() - step));
  if (mouse.y > to.y - edge) {
    ImGui::SetScrollY(std::min(ImGui::GetScrollMaxY(), ImGui::GetScrollY() + step));
  }
}

void BoardView::receivePedal() {
  const ImVec2 boardMin = ImGui::GetItemRectMin();
  const ImVec2 boardMax = ImGui::GetItemRectMax();
  if (!ImGui::BeginDragDropTarget()) return;

  // The closest row, and in it the closest gap, counting from the one before the
  // first pedal.
  const ImVec2 mouse = ImGui::GetMousePos();
  const Row* row = nullptr;
  std::size_t gap = 0;
  if (!rows_.empty()) {
    const auto below = std::ranges::find_if(
        rows_, [&](const Row& each) { return mouse.y < each.bottom + 0.5f * rowGap; });
    row = below != rows_.end() ? &*below : &rows_.back();
    gap = row->first;
    while (gap < row->end && 0.5f * (places_[gap].from.x + places_[gap].to.x) < mouse.x) gap++;
  }

  constexpr ImGuiDragDropFlags flags =
      ImGuiDragDropFlags_AcceptBeforeDelivery | ImGuiDragDropFlags_AcceptNoDrawDefaultRect;
  bool changesSomething = false;
  if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(typePayload, flags)) {
    changesSomething = true;
    if (payload->IsDelivery()) {
      edits_.add(
          {static_cast<const char*>(payload->Data), static_cast<std::size_t>(payload->DataSize)},
          gap);
    }
  } else if (payload = ImGui::AcceptDragDropPayload(slotPayload, flags); payload) {
    const std::size_t from = *static_cast<const std::size_t*>(payload->Data);
    // Taking it out first moves everything after it one slot forward.
    const std::size_t to = gap > from ? gap - 1 : gap;
    changesSomething = to != from;
    if (payload->IsDelivery()) edits_.move(from, to);
  }
  ImGui::EndDragDropTarget();

  if (!changesSomething || !row) return;
  const float x = gap > row->first ? places_[gap - 1].to.x + 0.5f * cardGap
                                   : places_[gap].from.x - 0.5f * cardGap;
  ImDrawList* draw = ImGui::GetForegroundDrawList();
  draw->PushClipRect(boardMin, boardMax);
  draw->AddRectFilled({x - 8.0f, row->top - 4.0f}, {x + 8.0f, row->bottom + 4.0f},
                      theme::fade(theme::accent, 0.18f), 8.0f);
  draw->AddRectFilled({x - 2.0f, row->top}, {x + 2.0f, row->bottom}, theme::accent, 2.0f);
  draw->PopClipRect();
}

}  // namespace amp
