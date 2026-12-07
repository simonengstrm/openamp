#pragma once
#include <string>
#include <string_view>

#include "imgui.h"

namespace amp::theme {

inline constexpr ImU32 background = IM_COL32(15, 16, 19, 255);
inline constexpr ImU32 panel = IM_COL32(23, 25, 30, 255);
inline constexpr ImU32 raised = IM_COL32(34, 37, 44, 255);
inline constexpr ImU32 border = IM_COL32(43, 47, 56, 255);
inline constexpr ImU32 text = IM_COL32(232, 230, 225, 255);
inline constexpr ImU32 dimText = IM_COL32(141, 146, 156, 255);
inline constexpr ImU32 accent = IM_COL32(240, 166, 60, 255);
inline constexpr ImU32 good = IM_COL32(76, 195, 138, 255);
inline constexpr ImU32 bad = IM_COL32(229, 87, 93, 255);

// Null if the computer doesn't have them, which stands for the default font.
struct Fonts {
  ImFont* display = nullptr;  // for names on things
  ImFont* bold = nullptr;
};
const Fonts& fonts();

// Once, while ImGui is being set up.
void apply();

// `amount` of the second color, and the rest of the first.
ImU32 mix(ImU32 first, ImU32 second, float amount);
ImU32 fade(ImU32 color, float amount);

// Drawing that isn't an ImGui item. Like ImGui's own, it fades with the style's
// alpha, so that a whole group of things can be made to look inactive.
// ---------------------------------------------------------------------------

struct TextStyle {
  ImFont* font = nullptr;
  float size = 18.0f;
  ImU32 color = text;
};
enum class Align { left, center, right };

// At the given point, which is the top of the text and its left, center or right.
// Text that is wider than maxWidth gets smaller, and in the end is cut off.
void drawText(ImVec2 at, std::string_view content, const TextStyle& style,
              Align align = Align::left, float maxWidth = 0.0f);

// A filled rectangle that is lighter or darker towards the bottom.
void drawGradient(ImVec2 from, ImVec2 to, ImU32 top, ImU32 bottom, float rounding);
void drawGradientCircle(ImVec2 center, float radius, ImU32 top, ImU32 bottom);
void drawShadow(ImVec2 from, ImVec2 to, float rounding);
void drawGlow(ImVec2 center, float radius, ImU32 color);

// The small capitals above a part of the window.
void heading(std::string_view content);
void warning(std::string_view content);
// Advice that may be ignored, wrapped beside the word "Tip".
void tip(std::string_view content);
float tipIndent();

// A button that stands out, for what a dialog is about.
bool mainButton(const char* label, ImU32 color, ImVec2 size);

}  // namespace amp::theme
