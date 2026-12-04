#include "widgets.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <numbers>
#include <string>

#include "theme.h"

namespace amp::widgets {

namespace {

constexpr float pi = std::numbers::pi_v<float>;
// From half past seven to half past four, like every knob there is.
constexpr float firstAngle = 0.75f * pi;
constexpr float lastAngle = 2.25f * pi;

constexpr float knobRadius = 20.0f;
constexpr float pixelsPerTurn = 180.0f;  // of dragging, for the whole range
constexpr float fineness = 8.0f;

constexpr float nameSize = 17.0f;
constexpr float valueSize = 15.5f;

// With as many decimals as the range deserves.
std::string format(const KnobSpec& spec, float value) {
  const float range = spec.max - spec.min;
  char number[32];
  std::snprintf(number, sizeof number,
                range >= 200.0f  ? "%.0f"
                : range >= 20.0f ? "%.1f"
                                 : "%.2f",
                value);
  return spec.unit.empty() ? number : std::string(number) + " " + spec.unit;
}

ImVec2 onCircle(ImVec2 center, float radius, float angle) {
  return {center.x + radius * std::cos(angle), center.y + radius * std::sin(angle)};
}

// Where the filled part starts: at zero if the range goes both ways from there.
float originOf(const KnobSpec& spec) {
  return spec.min < 0.0f && spec.max > 0.0f ? toPosition(spec, 0.0f) : 0.0f;
}

void drawKnob(ImVec2 corner, ImVec2 size, const KnobSpec& spec, float value, bool isUsed,
              const ControlColors& colors) {
  ImDrawList* draw = ImGui::GetWindowDrawList();
  const ImVec2 center{corner.x + 0.5f * size.x, corner.y + 48.0f};
  const auto angle = [](float position) {
    return firstAngle + position * (lastAngle - firstAngle);
  };
  const float position = toPosition(spec, value);

  const auto arc = [&](float from, float to, ImU32 color) {
    if (std::abs(to - from) < 1e-3f) return;
    draw->PathArcTo(center, knobRadius + 6.0f, angle(std::min(from, to)),
                    angle(std::max(from, to)));
    draw->PathStroke(ImGui::GetColorU32(color), ImDrawFlags_None, 3.0f);
  };
  arc(0.0f, 1.0f, IM_COL32(0, 0, 0, 90));
  arc(originOf(spec), position, colors.value);

  draw->AddCircleFilled({center.x, center.y + 3.0f}, knobRadius + 1.0f,
                        ImGui::GetColorU32(IM_COL32(0, 0, 0, 80)));
  draw->AddCircleFilled(center, knobRadius, ImGui::GetColorU32(IM_COL32(17, 18, 21, 255)));
  const float light = isUsed ? 0.12f : 0.0f;
  theme::drawGradientCircle(center, knobRadius - 2.0f,
                            theme::mix(IM_COL32(88, 91, 99, 255), IM_COL32_WHITE, light),
                            theme::mix(IM_COL32(34, 36, 41, 255), IM_COL32_WHITE, light));
  theme::drawGradientCircle(center, knobRadius - 5.0f,
                            theme::mix(IM_COL32(48, 50, 56, 255), IM_COL32_WHITE, light),
                            theme::mix(IM_COL32(58, 60, 67, 255), IM_COL32_WHITE, light));
  draw->AddLine(onCircle(center, 6.0f, angle(position)),
                onCircle(center, knobRadius - 3.0f, angle(position)),
                ImGui::GetColorU32(IM_COL32(245, 243, 238, 255)), 3.0f);

  theme::drawText({center.x, corner.y}, spec.name, {.size = nameSize, .color = colors.text},
                  theme::Align::center, size.x - 4.0f);
  theme::drawText(
      {center.x, corner.y + 75.0f}, format(spec, value),
      {.size = valueSize, .color = isUsed ? colors.text : theme::fade(colors.text, 0.7f)},
      theme::Align::center, size.x - 4.0f);
}

constexpr float sliderInset = 8.0f;

void drawSlider(ImVec2 corner, ImVec2 size, const KnobSpec& spec, float value, bool isUsed,
                const ControlColors& colors) {
  ImDrawList* draw = ImGui::GetWindowDrawList();
  const float left = corner.x + sliderInset;
  const float right = corner.x + size.x - sliderInset;
  const float y = corner.y + 31.0f;
  const auto x = [&](float position) { return left + position * (right - left); };
  const auto bar = [&](float from, float to, ImU32 color) {
    draw->AddRectFilled({std::min(from, to), y - 3.0f}, {std::max(from, to), y + 3.0f},
                        ImGui::GetColorU32(color), 3.0f);
  };
  const float position = toPosition(spec, value);
  bar(left - 3.0f, right + 3.0f, IM_COL32(0, 0, 0, 110));
  bar(x(originOf(spec)), x(position), colors.value);

  const ImVec2 handle{x(position), y};
  draw->AddCircleFilled({handle.x, handle.y + 2.0f}, 9.0f,
                        ImGui::GetColorU32(IM_COL32(0, 0, 0, 80)));
  theme::drawGradientCircle(handle, isUsed ? 9.0f : 8.0f, IM_COL32(236, 234, 229, 255),
                            IM_COL32(164, 162, 158, 255));

  const std::string number = format(spec, value);
  const float numberWidth = 0.45f * size.x;
  theme::drawText({left, corner.y}, spec.name, {.size = nameSize, .color = colors.text},
                  theme::Align::left, right - left - numberWidth);
  theme::drawText(
      {right, corner.y}, number,
      {.size = nameSize, .color = isUsed ? colors.text : theme::fade(colors.text, 0.7f)},
      theme::Align::right, numberWidth);
}

// Returns whether a number was entered.
bool typeValue(const KnobSpec& spec, float& value) {
  if (!ImGui::BeginPopup("type")) return false;
  bool isDone = false;
  if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
  ImGui::SetNextItemWidth(90.0f);
  float typed = value;
  if (ImGui::InputFloat("##value", &typed, 0.0f, 0.0f, "%.5g",
                        ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll) &&
      std::isfinite(typed)) {
    value = std::clamp(typed, spec.min, spec.max);
    isDone = true;
    ImGui::CloseCurrentPopup();
  }
  if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) ImGui::CloseCurrentPopup();
  if (!spec.unit.empty()) {
    ImGui::SameLine();
    ImGui::TextUnformatted(spec.unit.c_str());
  }
  ImGui::EndPopup();
  return isDone;
}

}  // namespace

ImVec2 controlSize(ControlStyle style) {
  return style == ControlStyle::knobs ? ImVec2{82.0f, 94.0f} : ImVec2{178.0f, 47.0f};
}

bool control(ControlStyle style, const KnobSpec& spec, float& value, ImVec2 size,
             const ControlColors& colors) {
  const ImVec2 corner = ImGui::GetCursorScreenPos();
  ImGui::PushID(&spec);
  ImGui::InvisibleButton("control", size);
  const ImGuiIO& io = ImGui::GetIO();
  const bool isActive = ImGui::IsItemActive();
  const bool isUsed = isActive || ImGui::IsItemHovered();
  const float before = value;

  if (ImGui::IsItemHovered() && (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) ||
                                 (io.KeyCtrl && ImGui::IsMouseClicked(ImGuiMouseButton_Left)))) {
    ImGui::OpenPopup("type");
  } else if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) {
    value = spec.initial;
  } else if (isActive && !io.KeyCtrl) {
    // Up and to the right is more, whichever comes easier.
    const float distance =
        style == ControlStyle::knobs ? io.MouseDelta.x - io.MouseDelta.y : io.MouseDelta.x;
    const float length = style == ControlStyle::knobs ? pixelsPerTurn : size.x - 2.0f * sliderInset;
    float position = toPosition(spec, value);
    if (style == ControlStyle::sliders && !io.KeyShift) {
      position = (io.MousePos.x - corner.x - sliderInset) / length;
    } else {
      position += distance / (io.KeyShift ? fineness * length : length);
    }
    value = toValue(spec, std::clamp(position, 0.0f, 1.0f));
  }
  if (isUsed) {
    ImGui::SetMouseCursor(style == ControlStyle::knobs ? ImGuiMouseCursor_ResizeNS
                                                       : ImGuiMouseCursor_ResizeEW);
  }
  typeValue(spec, value);
  ImGui::PopID();

  const auto draw = style == ControlStyle::knobs ? drawKnob : drawSlider;
  draw(corner, size, spec, value, isUsed, colors);
  return value != before;
}

bool footswitch(const char* id, float radius) {
  const ImVec2 corner = ImGui::GetCursorScreenPos();
  const bool clicked = ImGui::InvisibleButton(id, {2.0f * radius, 2.0f * radius});
  const bool isDown = ImGui::IsItemActive();
  if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
  const float light = ImGui::IsItemHovered() ? 0.15f : 0.0f;
  const auto metal = [&](int shade) {
    return theme::mix(IM_COL32(shade, shade, shade + 4, 255), IM_COL32_WHITE, light);
  };

  const ImVec2 center{corner.x + radius, corner.y + radius};
  ImDrawList* draw = ImGui::GetWindowDrawList();
  draw->AddCircleFilled({center.x, center.y + 3.0f}, radius,
                        ImGui::GetColorU32(IM_COL32(0, 0, 0, 80)));
  draw->AddNgonFilled(center, radius, ImGui::GetColorU32(metal(104)), 6);
  theme::drawGradientCircle(center, 0.80f * radius, metal(84), metal(150));
  const float dome = (isDown ? 0.58f : 0.64f) * radius;
  theme::drawGradientCircle(center, dome, metal(isDown ? 170 : 224), metal(isDown ? 120 : 128));
  theme::drawGradientCircle(center, 0.72f * dome, metal(isDown ? 150 : 190),
                            metal(isDown ? 140 : 168));
  return clicked;
}

void drawLed(ImVec2 center, float radius, bool isOn, ImU32 color) {
  ImDrawList* draw = ImGui::GetWindowDrawList();
  draw->AddCircleFilled(center, radius + 2.5f, ImGui::GetColorU32(IM_COL32(20, 20, 22, 255)));
  if (!isOn) {
    draw->AddCircleFilled(center, radius,
                          ImGui::GetColorU32(theme::mix(color, IM_COL32(24, 20, 20, 255), 0.82f)));
    return;
  }
  theme::drawGlow(center, 4.5f * radius, color);
  draw->AddCircleFilled(center, radius, ImGui::GetColorU32(color));
  draw->AddCircleFilled({center.x - 0.2f * radius, center.y - 0.25f * radius}, 0.45f * radius,
                        ImGui::GetColorU32(IM_COL32(255, 255, 255, 190)));
}

bool closeButton(const char* id, float size, ImU32 color) {
  const ImVec2 corner = ImGui::GetCursorScreenPos();
  const bool clicked = ImGui::InvisibleButton(id, {size, size});
  const bool isHovered = ImGui::IsItemHovered();
  const ImVec2 center{corner.x + 0.5f * size, corner.y + 0.5f * size};
  ImDrawList* draw = ImGui::GetWindowDrawList();
  if (isHovered) {
    draw->AddCircleFilled(center, 0.5f * size, ImGui::GetColorU32(IM_COL32(0, 0, 0, 90)));
  }
  const ImU32 ink = ImGui::GetColorU32(color, isHovered ? 1.0f : 0.45f);
  const float arm = 0.18f * size;
  draw->AddLine({center.x - arm, center.y - arm}, {center.x + arm, center.y + arm}, ink, 1.6f);
  draw->AddLine({center.x + arm, center.y - arm}, {center.x - arm, center.y + arm}, ink, 1.6f);
  return clicked;
}

int choice(const char* id, int current, std::initializer_list<const char*> names, ImVec2 size) {
  ImGui::PushID(id);
  const ImVec2 corner = ImGui::GetCursorScreenPos();
  ImGui::GetWindowDrawList()->AddRectFilled(corner, {corner.x + size.x, corner.y + size.y},
                                            ImGui::GetColorU32(theme::panel), 0.5f * size.y);
  const float width = size.x / static_cast<float>(names.size());
  int index = 0;
  int chosen = current;
  for (const char* name : names) {
    if (index > 0) ImGui::SameLine(0.0f, 0.0f);
    const ImVec2 at = ImGui::GetCursorScreenPos();
    if (ImGui::InvisibleButton(name, {width, size.y})) chosen = index;
    const bool isHovered = ImGui::IsItemHovered();
    if (isHovered) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    if (index == current) {
      ImGui::GetWindowDrawList()->AddRectFilled({at.x + 2, at.y + 2},
                                                {at.x + width - 2, at.y + size.y - 2},
                                                ImGui::GetColorU32(theme::accent), 0.5f * size.y);
    }
    const ImU32 ink = index == current ? theme::background
                      : isHovered      ? theme::text
                                       : theme::dimText;
    theme::drawText({at.x + 0.5f * width, at.y + 0.5f * (size.y - 18.0f) - 1.0f}, name,
                    {.font = theme::fonts().bold, .size = 15.0f, .color = ink},
                    theme::Align::center);
    index++;
  }
  ImGui::PopID();
  return chosen;
}

}  // namespace amp::widgets
