#include "library_panel.h"

#include <algorithm>

#include "board/placement.h"
#include "gui/pedal_card.h"
#include "imgui.h"
#include "theme.h"

namespace amp {

namespace {

void hint(const char* text) {
  ImGui::PushTextWrapPos(0.0f);
  ImGui::TextDisabled("%s", text);
  ImGui::PopTextWrapPos();
}

// A tiny pedal in the colors of the real one.
void drawChip(ImVec2 center, const std::string& type) {
  const PedalSkin skin = skinOf(type);
  constexpr float halfWidth = 8.0f;
  constexpr float halfHeight = 10.0f;
  const ImVec2 from{center.x - halfWidth, center.y - halfHeight};
  const ImVec2 to{center.x + halfWidth, center.y + halfHeight};
  theme::drawGradient(from, to, theme::mix(skin.body, IM_COL32_WHITE, 0.18f), skin.body, 3.0f);
  ImDrawList* draw = ImGui::GetWindowDrawList();
  draw->AddRect(from, to, IM_COL32(255, 255, 255, 40), 3.0f);
  const ImU32 ink = theme::fade(skin.value, 0.9f);
  if (PedalLibrary::isCabinet(type)) {
    draw->AddCircle(center, 5.0f, ink, 0, 1.5f);
    return;
  }
  draw->AddCircleFilled({center.x - 3.5f, center.y - 4.5f}, 1.8f, ink);
  draw->AddCircleFilled({center.x + 3.5f, center.y - 4.5f}, 1.8f, ink);
  draw->AddCircleFilled({center.x, center.y + 4.5f}, 2.6f, IM_COL32(200, 200, 204, 255));
}

// What it is and where it goes, for the pedals that come with the app.
void drawAdvice(const PedalLibrary::Entry& entry) {
  if (!ImGui::BeginItemTooltip()) return;
  const PedalAdvice* advice = adviceFor(entry.type);
  ImGui::PushTextWrapPos(340.0f);
  ImGui::PushFont(theme::fonts().bold, 0.0f);
  ImGui::TextUnformatted(entry.name.c_str());
  ImGui::PopFont();
  if (advice) {
    ImGui::TextUnformatted(advice->what.data(), advice->what.data() + advice->what.size());
    ImGui::Dummy({0, 2});
    ImGui::PushStyleColor(ImGuiCol_Text, theme::accent);
    ImGui::TextUnformatted("Where it goes");
    ImGui::PopStyleColor();
    ImGui::TextUnformatted(advice->where.data(), advice->where.data() + advice->where.size());
    ImGui::Dummy({0, 2});
  }
  ImGui::TextDisabled(advice ? "Drag it onto the board, or double-click to put it there"
                             : "Drag it onto the board, or double-click to add it at the end");
  ImGui::PopTextWrapPos();
  ImGui::EndTooltip();
}

}  // namespace

void LibraryPanel::draw(float width, float height, const PedalChain& board) {
  const ImGuiPayload* dragged = ImGui::GetDragDropPayload();
  const bool takesBack = dragged && dragged->IsDataType(slotPayload);
  ImGui::PushStyleColor(ImGuiCol_Border, takesBack ? theme::accent : theme::border);
  ImGui::BeginChild("library", {width, height}, ImGuiChildFlags_Borders);
  ImGui::PopStyleColor();

  theme::heading(takesBack ? "DROP HERE TO TAKE IT OFF" : "PEDALS");
  drawEntries(library_.builtIn(), board);

  const std::vector<PedalLibrary::Entry> scripts = library_.scripts();
  ImGui::Dummy({0, 2});
  theme::heading("YOUR PEDALS");
  drawEntries(scripts, board);
  if (scripts.empty()) hint("Put a .pedal file in the pedals folder and it shows up here.");

  const std::vector<PedalLibrary::Entry> cabinets = library_.cabinets();
  ImGui::Dummy({0, 2});
  theme::heading("CABINETS");
  drawEntries(cabinets, board);
  const bool hasOwn = std::ranges::any_of(
      cabinets, [](const PedalLibrary::Entry& entry) { return entry.type.starts_with("ir:"); });
  if (!hasOwn) hint("Put impulse responses (WAV) in the cabinets folder to add your own.");
  ImGui::EndChild();

  if (!ImGui::BeginDragDropTarget()) return;
  if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(slotPayload)) {
    edits_.remove(*static_cast<const std::size_t*>(payload->Data));
  }
  ImGui::EndDragDropTarget();
}

void LibraryPanel::drawEntries(const std::vector<PedalLibrary::Entry>& entries,
                               const PedalChain& board) {
  constexpr float rowHeight = 26.0f;
  constexpr float chipSpace = 28.0f;
  for (const PedalLibrary::Entry& entry : entries) {
    ImGui::PushID(entry.type.c_str());
    const ImVec2 corner = ImGui::GetCursorScreenPos();
    const float width = ImGui::GetContentRegionAvail().x;
    ImGui::InvisibleButton("entry", {width, rowHeight});
    const bool isHovered = ImGui::IsItemHovered();
    if (isHovered) {
      ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
      drawAdvice(entry);
      ImGui::GetWindowDrawList()->AddRectFilled({corner.x - 6.0f, corner.y},
                                                {corner.x + width + 6.0f, corner.y + rowHeight},
                                                theme::raised, 6.0f);
      if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
        edits_.add(entry.type, usualSlotOn(board, entry.type));
      }
    }
    if (ImGui::BeginDragDropSource()) {
      ImGui::SetDragDropPayload(typePayload, entry.type.data(), entry.type.size());
      const ImVec2 at = ImGui::GetCursorScreenPos();
      drawChip({at.x + 9.0f, at.y + 11.0f}, entry.type);
      ImGui::Dummy({18.0f, 22.0f});
      ImGui::SameLine();
      ImGui::TextUnformatted(entry.name.c_str());
      ImGui::EndDragDropSource();
    }
    drawChip({corner.x + 9.0f, corner.y + 0.5f * rowHeight}, entry.type);
    theme::drawText({corner.x + chipSpace, corner.y + 3.0f}, entry.name, {.size = 17.0f},
                    theme::Align::left, width - chipSpace);
    ImGui::SetCursorScreenPos({corner.x, corner.y + rowHeight + 2.0f});
    ImGui::PopID();
  }
  ImGui::Dummy({0, 0});
}

}  // namespace amp
