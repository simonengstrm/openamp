#include "pedal_card.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <string>
#include <vector>

#include "board/placement.h"
#include "engine/looper.h"
#include "gui/looper_controls.h"
#include "theme.h"

namespace amp {

namespace {

constexpr float padding = 14.0f;
constexpr float topHeight = 30.0f;    // the light
constexpr float bodyHeight = 188.0f;  // two rows of knobs, or four sliders
constexpr float nameHeight = 30.0f;
constexpr float switchHeight = 62.0f;
constexpr float switchRadius = 22.0f;
constexpr float choiceHeight = 38.0f;
constexpr float rounding = 14.0f;

constexpr ImU32 cream = IM_COL32(244, 236, 216, 255);
constexpr ImU32 gold = IM_COL32(214, 172, 92, 255);
constexpr ImU32 red = IM_COL32(255, 72, 62, 255);

// For the user's own pedals.
constexpr std::array scriptColors = {
    IM_COL32(184, 92, 44, 255),  IM_COL32(38, 128, 128, 255), IM_COL32(164, 60, 60, 255),
    IM_COL32(168, 128, 36, 255), IM_COL32(164, 70, 116, 255), IM_COL32(100, 116, 46, 255),
    IM_COL32(78, 88, 164, 255),  IM_COL32(122, 84, 62, 255),
};

// The same on every computer and forever, which std::hash is not.
std::uint32_t hashOf(const std::string& text) {
  std::uint32_t hash = 2166136261u;
  for (const char c : text) hash = (hash ^ static_cast<unsigned char>(c)) * 16777619u;
  return hash;
}

ImU32 colorOfScript(const std::string& type) {
  // Similar names differ most in the upper bits.
  return scriptColors[(hashOf(type) >> 28) % scriptColors.size()];
}

// Cloth in front of the faint shapes of speakers.
void drawGrille(ImVec2 from, ImVec2 to) {
  ImDrawList* draw = ImGui::GetWindowDrawList();
  draw->PushClipRect(from, to, true);
  const ImVec2 center{0.5f * (from.x + to.x), 0.5f * (from.y + to.y)};
  const float radius = 0.46f * std::min(to.x - from.x, to.y - from.y);
  for (const float part : {1.0f, 0.90f, 0.42f, 0.36f}) {
    draw->AddCircle(center, part * radius, ImGui::GetColorU32(IM_COL32(0, 0, 0, 75)), 0, 3.0f);
  }
  const ImU32 thread = ImGui::GetColorU32(IM_COL32(255, 236, 200, 12));
  const float height = to.y - from.y;
  for (float x = from.x - height; x < to.x; x += 7.0f) {
    draw->AddLine({x, from.y}, {x + height, to.y}, thread);
    draw->AddLine({x + height, from.y}, {x, to.y}, thread);
  }
  draw->PopClipRect();
}

}  // namespace

PedalSkin skinOf(const std::string& type) {
  if (PedalLibrary::isCabinet(type)) return {IM_COL32(62, 52, 43, 255), cream, gold, red};
  if (type == "builtin:Amp") return {IM_COL32(40, 38, 40, 255), cream, gold, red};
  const ImU32 body = type == "builtin:Gate"     ? IM_COL32(88, 98, 112, 255)
                     : type == "builtin:Drive"  ? IM_COL32(52, 124, 78, 255)
                     : type == "builtin:Filter" ? IM_COL32(112, 82, 158, 255)
                     : type == "builtin:Delay"  ? IM_COL32(44, 102, 156, 255)
                     : type == "builtin:Looper" ? IM_COL32(122, 44, 58, 255)
                                                : colorOfScript(type);
  return {body, IM_COL32(255, 255, 255, 255), IM_COL32(255, 236, 190, 255), red};
}

std::string labelOf(const std::string& name) {
  std::string label = name;
  for (char& c : label) {
    c = c == '_' ? ' ' : static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
  }
  return label;
}

PedalCard::PedalCard(const Pedal& pedal, widgets::ControlStyle style, float maxWidth)
    : style_(style),
      isCabinet_(PedalLibrary::isCabinet(pedal.type())),
      isLooper_(dynamic_cast<const Looper*>(&pedal) != nullptr),
      cell_(widgets::controlSize(style)) {
  const std::size_t count = pedal.knobs().size();
  const float freeHeight = bodyHeight - (isCabinet_ ? choiceHeight : 0.0f);
  const auto fitting = std::max<std::size_t>(1, static_cast<std::size_t>(freeHeight / cell_.y));
  const auto widest =
      std::max<std::size_t>(1, static_cast<std::size_t>((maxWidth - 2.0f * padding) / cell_.x));

  // Fewest columns that fit the usual height, but a lone row is spread out.
  columns_ = std::max<std::size_t>(1, (count + fitting - 1) / fitting);
  if (style == widgets::ControlStyle::knobs) columns_ = std::max<std::size_t>(columns_, 2);
  columns_ = std::min(columns_, widest);
  rows_ = std::max<std::size_t>(1, (count + columns_ - 1) / columns_);

  const float extraHeight = std::max(0.0f, static_cast<float>(rows_) * cell_.y - freeHeight);
  const float minWidth = isCabinet_ ? 3.0f * 82.0f : 160.0f;  // a cabinet has long names
  size_ = {2.0f * padding + std::max(minWidth, static_cast<float>(columns_) * cell_.x),
           topHeight + bodyHeight + nameHeight + switchHeight + extraHeight};
  if (isCabinet_ && columns_ == 1) cell_.x = minWidth;
  if (isLooper_) {
    size_ = {2.0f * padding + looperWidth, topHeight + bodyHeight + nameHeight + switchHeight};
  }
}

void PedalCard::draw(Pedal& pedal, std::size_t slot, ImVec2 corner, const PedalLibrary& library,
                     BoardEdits& edits) const {
  const bool isOn = pedal.isEnabled();
  const PedalSkin skin = skinOf(pedal.type());
  const ImVec2 end{corner.x + size_.x, corner.y + size_.y};
  const float centerX = 0.5f * (corner.x + end.x);
  ImGui::PushID(&pedal);

  // The box. Switched off, it stands in the dark.
  const ImU32 body = isOn ? skin.body : theme::mix(skin.body, theme::background, 0.5f);
  theme::drawShadow(corner, end, rounding);
  theme::drawGradient(corner, end, theme::mix(body, IM_COL32_WHITE, 0.14f),
                      theme::mix(body, IM_COL32_BLACK, 0.22f), rounding);
  if (isCabinet_) {
    drawGrille({corner.x + 8, corner.y + 8}, {end.x - 8, end.y - 8});
  }
  ImDrawList* draw = ImGui::GetWindowDrawList();
  if (isCabinet_ || pedal.type() == "builtin:Amp") {
    draw->AddRect({corner.x + 5, corner.y + 5}, {end.x - 5, end.y - 5},
                  ImGui::GetColorU32(gold, isOn ? 0.75f : 0.35f), rounding - 4.0f, 0, 1.5f);
  }
  draw->AddRect(corner, end, ImGui::GetColorU32(IM_COL32(255, 255, 255, 26)), rounding);

  // Wherever there is no knob or button, it is something to drag it by.
  ImGui::SetCursorScreenPos(corner);
  ImGui::SetNextItemAllowOverlap();
  ImGui::InvisibleButton("box", size_);
  if (const PedalAdvice* advice = adviceFor(pedal.type()); advice && ImGui::BeginItemTooltip()) {
    ImGui::PushTextWrapPos(340.0f);
    ImGui::PushStyleColor(ImGuiCol_Text, theme::accent);
    ImGui::TextUnformatted("Where it goes");
    ImGui::PopStyleColor();
    ImGui::TextUnformatted(advice->where.data(), advice->where.data() + advice->where.size());
    ImGui::PopTextWrapPos();
    ImGui::EndTooltip();
  }
  if (ImGui::BeginDragDropSource(ImGuiDragDropFlags_SourceNoPreviewTooltip)) {
    ImGui::SetDragDropPayload(slotPayload, &slot, sizeof slot);
    ImGui::EndDragDropSource();
  }

  widgets::drawLed({centerX, corner.y + 0.5f * topHeight + 3.0f}, 5.0f, isOn && !pedal.hasFailed(),
                   skin.light);
  constexpr float closeSize = 22.0f;
  ImGui::SetCursorScreenPos({end.x - closeSize - 9.0f, corner.y + 8.0f});
  if (widgets::closeButton("remove", closeSize, skin.text)) edits.remove(slot);
  ImGui::SetItemTooltip("Take it off the board");

  const float alpha = ImGui::GetStyle().Alpha;
  ImGui::PushStyleVar(ImGuiStyleVar_Alpha, isOn ? alpha : 0.6f * alpha);
  const ImVec2 inside{corner.x + padding, corner.y + topHeight};
  if (pedal.hasFailed()) {
    ImGui::SetCursorScreenPos({inside.x, inside.y + 30.0f});
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + size_.x - 2.0f * padding);
    ImGui::TextUnformatted(
        "Stopped: the result was infinite or not a number. Switch off and on to retry.");
    ImGui::PopTextWrapPos();
  } else if (isLooper_) {
    auto& looper = static_cast<Looper&>(pedal);
    drawLooperTracks(looper, style_, inside, bodyHeight, {skin.text, skin.value});
    drawLooperFooter(looper, {inside.x, end.y - switchHeight}, {looperWidth, switchHeight - 8.0f},
                     skin.text);
  } else {
    if (isCabinet_) drawCabinetChoice(pedal, slot, inside, library, edits);
    drawControls(pedal, inside, skin);
  }

  const float nameY = end.y - switchHeight - nameHeight;
  theme::drawText({centerX, nameY + 2.0f}, isCabinet_ ? "CABINET" : labelOf(pedal.name()),
                  {.font = theme::fonts().display, .size = 23.0f, .color = skin.text},
                  theme::Align::center, size_.x - 2.0f * padding);
  ImGui::PopStyleVar();

  ImGui::SetCursorScreenPos({centerX - switchRadius, nameY + nameHeight + 4.0f});
  if (widgets::footswitch("switch", switchRadius)) pedal.setEnabled(!isOn);
  ImGui::SetItemTooltip(isOn ? "Switch off" : "Switch on");
  ImGui::PopID();
}

void PedalCard::drawControls(Pedal& pedal, ImVec2 corner, const PedalSkin& skin) const {
  const std::size_t count = pedal.knobs().size();
  if (count == 0) return;
  const float top = isCabinet_ ? choiceHeight : 0.0f;
  const float height = size_.y - topHeight - nameHeight - switchHeight - top;
  // In the middle, with the last row centered if it is shorter.
  const float startY = corner.y + top + 0.5f * (height - static_cast<float>(rows_) * cell_.y);
  for (std::size_t i = 0; i < count; i++) {
    const std::size_t row = i / columns_;
    const std::size_t inRow = std::min(columns_, count - row * columns_);
    const float rowWidth = static_cast<float>(inRow) * cell_.x;
    ImGui::SetCursorScreenPos({corner.x + 0.5f * (size_.x - 2.0f * padding - rowWidth) +
                                   static_cast<float>(i % columns_) * cell_.x,
                               startY + static_cast<float>(row) * cell_.y});
    float value = pedal.knob(i);
    if (widgets::control(style_, pedal.knobs()[i], value, cell_, {skin.text, skin.value})) {
      pedal.setKnob(i, value);
    }
  }
}

void PedalCard::drawCabinetChoice(const Pedal& pedal, std::size_t slot, ImVec2 corner,
                                  const PedalLibrary& library, BoardEdits& edits) const {
  // Going through them while playing is how to find the right one.
  ImGui::PushStyleColor(ImGuiCol_FrameBg, IM_COL32(0, 0, 0, 120));
  ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, IM_COL32(0, 0, 0, 160));
  ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(0, 0, 0, 120));
  ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(0, 0, 0, 190));
  constexpr float gap = 4.0f;
  const float arrow = ImGui::GetFrameHeight();
  const float width = size_.x - 2.0f * padding;
  ImGui::SetCursorScreenPos({corner.x, corner.y + 4.0f});
  if (ImGui::ArrowButton("previous", ImGuiDir_Left)) edits.stepCabinet(slot, -1);
  ImGui::SameLine(0, gap);
  ImGui::SetNextItemWidth(width - 2.0f * (arrow + gap));
  if (ImGui::BeginCombo("##cabinet", pedal.name().c_str(),
                        ImGuiComboFlags_NoArrowButton | ImGuiComboFlags_HeightLarge)) {
    const std::vector<PedalLibrary::Entry> all = library.cabinets();
    for (std::size_t i = 0; i < all.size(); i++) {
      const bool isCurrent = all[i].type == pedal.type();
      ImGui::PushID(static_cast<int>(i));
      if (ImGui::Selectable(all[i].name.c_str(), isCurrent)) edits.setCabinet(slot, all[i].type);
      if (isCurrent && ImGui::IsWindowAppearing()) ImGui::SetScrollHereY();
      ImGui::PopID();
    }
    ImGui::EndCombo();
  }
  ImGui::SetItemTooltip("%s", pedal.name().c_str());
  ImGui::SameLine(0, gap);
  if (ImGui::ArrowButton("next", ImGuiDir_Right)) edits.stepCabinet(slot, 1);
  ImGui::PopStyleColor(4);
}

}  // namespace amp
