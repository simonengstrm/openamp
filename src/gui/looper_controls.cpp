#include "looper_controls.h"

#include <cmath>
#include <format>
#include <numbers>
#include <string>

#include "theme.h"

namespace amp {

namespace {

using State = Looper::State;

constexpr float pi = std::numbers::pi_v<float>;
constexpr float trackWidth = looperWidth / static_cast<float>(Looper::trackCount);
constexpr float buttonRadius = 24.0f;

constexpr ImU32 recordingColor = IM_COL32(255, 72, 62, 255);

ImU32 colorOf(State state, bool isMuted) {
  switch (state) {
    case State::recording:
      return recordingColor;
    case State::overdubbing:
      return theme::accent;
    case State::playing:
      return isMuted ? theme::dimText : theme::good;
    case State::empty:
      break;
  }
  return theme::dimText;
}

const char* helpFor(State state, bool isOn) {
  if (!isOn && state != State::empty) return "Start the loops";
  switch (state) {
    case State::recording:
      return "Stop recording and play it";
    case State::overdubbing:
      return "Stop recording on top";
    case State::playing:
      return "Record on top";
    case State::empty:
      break;
  }
  return "Record";
}

// What the next press does, as on any recorder: a circle records, a triangle plays, and a
// plus adds.
void drawSymbol(ImVec2 center, State state, bool isOn, ImU32 ink) {
  ImDrawList* draw = ImGui::GetWindowDrawList();
  if (state == State::empty) {
    draw->AddCircleFilled(center, 6.0f, ImGui::GetColorU32(recordingColor));
  } else if (state == State::playing && isOn) {
    draw->AddLine({center.x - 6.0f, center.y}, {center.x + 6.0f, center.y}, ink, 2.5f);
    draw->AddLine({center.x, center.y - 6.0f}, {center.x, center.y + 6.0f}, ink, 2.5f);
  } else {
    draw->AddTriangleFilled({center.x - 4.5f, center.y - 6.5f}, {center.x + 7.0f, center.y},
                            {center.x - 4.5f, center.y + 6.5f}, ink);
  }
}

// The ring around it shows where in the loop we are.
void drawTrackButton(Looper& looper, std::size_t track, ImVec2 center) {
  ImGui::SetCursorScreenPos({center.x - buttonRadius, center.y - buttonRadius});
  // At once, not when the button comes back up: this is about timing.
  ImGui::InvisibleButton("record", {2.0f * buttonRadius, 2.0f * buttonRadius});
  if (ImGui::IsItemClicked()) looper.press(track);
  const State state = looper.state(track);
  const bool isOn = looper.isEnabled();
  const bool isHovered = ImGui::IsItemHovered();
  if (isHovered) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
  ImGui::SetItemTooltip("%s (key %d)", helpFor(state, isOn), static_cast<int>(track) + 1);

  ImDrawList* draw = ImGui::GetWindowDrawList();
  const ImU32 color = colorOf(state, looper.isMuted(track));
  const bool isRecording = state == State::recording || state == State::overdubbing;
  if (isRecording && isOn) theme::drawGlow(center, 1.45f * buttonRadius, color);
  draw->AddCircleFilled(center, buttonRadius, ImGui::GetColorU32(IM_COL32(17, 18, 21, 255)));
  const ImU32 face = theme::mix(IM_COL32(44, 46, 52, 255), color, isRecording ? 0.45f : 0.10f);
  draw->AddCircleFilled(
      center, buttonRadius - 6.0f,
      ImGui::GetColorU32(theme::mix(face, IM_COL32_WHITE, isHovered ? 0.12f : 0.0f)));

  if (state != State::empty) {
    const double length = looper.loopSeconds();
    // Nobody knows yet how far it is to the end of the first recording.
    const float part = length > 0.0 ? static_cast<float>(looper.positionSeconds() / length) : 1.0f;
    draw->PathArcTo(center, buttonRadius - 3.0f, -0.5f * pi, (2.0f * part - 0.5f) * pi);
    draw->PathStroke(ImGui::GetColorU32(color), 0, 3.5f);
  }
  drawSymbol(center, state, isOn, ImGui::GetColorU32(theme::text));
}

void drawMuteAndClear(Looper& looper, std::size_t track, ImVec2 center, ImU32 text) {
  constexpr ImVec2 muteSize{48.0f, 19.0f};
  constexpr float clearSize = 19.0f;
  const float left = center.x - 0.5f * (muteSize.x + clearSize + 3.0f);
  const float top = center.y - 0.5f * muteSize.y;

  const bool isMuted = looper.isMuted(track);
  ImGui::SetCursorScreenPos({left, top});
  if (ImGui::InvisibleButton("mute", muteSize)) looper.setMuted(track, !isMuted);
  const bool isHovered = ImGui::IsItemHovered();
  if (isHovered) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
  ImGui::GetWindowDrawList()->AddRectFilled({left, top}, {left + muteSize.x, top + muteSize.y},
                                            ImGui::GetColorU32(isMuted     ? theme::accent
                                                               : isHovered ? IM_COL32(0, 0, 0, 130)
                                                                           : IM_COL32(0, 0, 0, 70)),
                                            5.0f);
  theme::drawText({left + 0.5f * muteSize.x, top + 1.0f}, isMuted ? "muted" : "mute",
                  {.size = 14.0f, .color = isMuted ? theme::background : text},
                  theme::Align::center);

  ImGui::SetCursorScreenPos({left + muteSize.x + 3.0f, top});
  if (widgets::closeButton("clear", clearSize, text)) looper.clear(track);
  ImGui::SetItemTooltip("Clear this track");
}

}  // namespace

void drawLooperTracks(Looper& looper, widgets::ControlStyle style, ImVec2 corner, float height,
                      const widgets::ControlColors& colors) {
  const float controlHeight = widgets::controlSize(style).y;
  constexpr float aboveControl = 2.0f * buttonRadius + 32.0f;
  const float top = corner.y + 0.5f * (height - aboveControl - controlHeight);
  for (std::size_t i = 0; i < Looper::trackCount; i++) {
    ImGui::PushID(static_cast<int>(i));
    const float left = corner.x + static_cast<float>(i) * trackWidth;
    const float centerX = left + 0.5f * trackWidth;
    drawTrackButton(looper, i, {centerX, top + buttonRadius});
    if (looper.state(i) != State::empty) {
      drawMuteAndClear(looper, i, {centerX, top + 2.0f * buttonRadius + 15.0f}, colors.text);
    }
    ImGui::SetCursorScreenPos({left, top + aboveControl});
    float level = looper.knob(i);
    if (widgets::control(style, looper.knobs()[i], level, {trackWidth, controlHeight}, colors)) {
      looper.setKnob(i, level);
    }
    ImGui::PopID();
  }
}

void drawLooperFooter(Looper& looper, ImVec2 corner, ImVec2 size, ImU32 text) {
  const double length = looper.loopSeconds();
  const double position = looper.positionSeconds();
  const bool hasRecording = looper.hasRecording();
  const std::string status = !hasRecording   ? "Press 1 to record"
                             : length == 0.0 ? std::format("Recording {:.1f} s", position)
                             : !looper.isEnabled()
                                 ? std::format("Stopped, {:.1f} s", length)
                                 : std::format("{:.1f} / {:.1f} s", position, length);
  const float textY = corner.y + 0.5f * size.y - 10.0f;
  theme::drawText({corner.x + 4.0f, textY}, status, {.size = 16.0f, .color = text});

  if (!hasRecording) return;
  constexpr ImVec2 buttonSize{80.0f, 26.0f};
  ImGui::SetCursorScreenPos(
      {corner.x + size.x - buttonSize.x, corner.y + 0.5f * (size.y - buttonSize.y)});
  ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(0, 0, 0, 70));
  ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(0, 0, 0, 130));
  ImGui::PushStyleColor(ImGuiCol_ButtonActive, IM_COL32(0, 0, 0, 180));
  if (ImGui::Button("Clear all", buttonSize)) looper.clearAll();
  ImGui::PopStyleColor(3);
}

void handleLooperKeys(Looper& looper) {
  for (int i = 0; i < static_cast<int>(Looper::trackCount); i++) {
    if (ImGui::IsKeyPressed(static_cast<ImGuiKey>(ImGuiKey_1 + i), false) ||
        ImGui::IsKeyPressed(static_cast<ImGuiKey>(ImGuiKey_Keypad1 + i), false)) {
      looper.press(static_cast<std::size_t>(i));
    }
  }
  if (ImGui::IsKeyPressed(ImGuiKey_0, false) || ImGui::IsKeyPressed(ImGuiKey_Keypad0, false)) {
    looper.setEnabled(!looper.isEnabled());
  }
}

}  // namespace amp
