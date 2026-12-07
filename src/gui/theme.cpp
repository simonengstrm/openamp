#include "theme.h"

#include <algorithm>
#include <cfloat>
#include <filesystem>
#include <initializer_list>
#include <system_error>

#include "imgui_internal.h"  // for the gradients

namespace amp::theme {

namespace {

Fonts loaded;

// Every system has fonts of its own, and every Linux keeps them somewhere else.
constexpr std::initializer_list<const char*> plainFonts = {
    "C:/Windows/Fonts/segoeui.ttf",
    "/System/Library/Fonts/Supplemental/Arial.ttf",
    "/usr/share/fonts/truetype/noto/NotoSans-Regular.ttf",
    "/usr/share/fonts/google-noto/NotoSans-Regular.ttf",
    "/usr/share/fonts/noto/NotoSans-Regular.ttf",
    "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
    "/usr/share/fonts/dejavu-sans-fonts/DejaVuSans.ttf",
    "/usr/share/fonts/TTF/DejaVuSans.ttf",
};
constexpr std::initializer_list<const char*> boldFonts = {
    "C:/Windows/Fonts/seguisb.ttf",
    "/System/Library/Fonts/Supplemental/Arial Bold.ttf",
    "/usr/share/fonts/truetype/noto/NotoSans-Bold.ttf",
    "/usr/share/fonts/google-noto/NotoSans-Bold.ttf",
    "/usr/share/fonts/noto/NotoSans-Bold.ttf",
    "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf",
    "/usr/share/fonts/dejavu-sans-fonts/DejaVuSans-Bold.ttf",
    "/usr/share/fonts/TTF/DejaVuSans-Bold.ttf",
};
constexpr std::initializer_list<const char*> displayFonts = {
    "C:/Windows/Fonts/bahnschrift.ttf",
    "/System/Library/Fonts/Supplemental/DIN Alternate Bold.ttf",
};

// The first one that is there.
ImFont* load(std::initializer_list<const char*> files, float size) {
  for (const char* file : files) {
    std::error_code error;
    if (!std::filesystem::exists(file, error)) continue;
    if (ImFont* font = ImGui::GetIO().Fonts->AddFontFromFileTTF(file, size)) return font;
  }
  return nullptr;
}

ImVec4 rgba(ImU32 color) { return ImGui::ColorConvertU32ToFloat4(color); }

// Draws something in white and colors it afterwards, from top to bottom.
template <typename Draw>
void drawShaded(float top, float bottom, ImU32 topColor, ImU32 bottomColor, Draw&& draw) {
  ImDrawList* list = ImGui::GetWindowDrawList();
  const int first = list->VtxBuffer.Size;
  draw(list, ImGui::GetColorU32(IM_COL32_WHITE));
  ImGui::ShadeVertsLinearColorGradientKeepAlpha(list, first, list->VtxBuffer.Size, {0.0f, top},
                                                {0.0f, bottom}, topColor, bottomColor);
}

}  // namespace

const Fonts& fonts() { return loaded; }

void apply() {
  ImFont* plain = load(plainFonts, 18.0f);
  // The one that comes with ImGui looks fine at any size.
  if (!plain) plain = ImGui::GetIO().Fonts->AddFontDefaultVector();
  ImGui::GetIO().FontDefault = plain;
  loaded = {.display = load(displayFonts, 20.0f), .bold = load(boldFonts, 18.0f)};

  ImGui::StyleColorsDark();
  ImGuiStyle& style = ImGui::GetStyle();
  style.WindowPadding = {16, 14};
  style.FramePadding = {8, 5};
  style.ItemSpacing = {10, 8};
  style.FrameRounding = 6;
  style.ChildRounding = 10;
  style.PopupRounding = 8;
  style.WindowRounding = 10;
  style.GrabRounding = 6;
  style.ScrollbarSize = 10;
  style.ScrollbarRounding = 5;
  style.PopupBorderSize = 1;

  const ImU32 lighter = mix(raised, IM_COL32_WHITE, 0.08f);
  const ImU32 lightest = mix(raised, IM_COL32_WHITE, 0.16f);
  const ImU32 selected = mix(panel, accent, 0.22f);
  const auto set = [&](ImGuiCol index, ImU32 color) { style.Colors[index] = rgba(color); };
  set(ImGuiCol_Text, text);
  set(ImGuiCol_TextDisabled, dimText);
  set(ImGuiCol_WindowBg, background);
  set(ImGuiCol_ChildBg, panel);
  set(ImGuiCol_PopupBg, panel);
  set(ImGuiCol_TitleBgActive, panel);
  set(ImGuiCol_Border, border);
  set(ImGuiCol_Separator, border);
  set(ImGuiCol_FrameBg, mix(background, panel, 0.3f));
  set(ImGuiCol_FrameBgHovered, raised);
  set(ImGuiCol_FrameBgActive, lighter);
  set(ImGuiCol_Button, raised);
  set(ImGuiCol_ButtonHovered, lighter);
  set(ImGuiCol_ButtonActive, lightest);
  set(ImGuiCol_Header, selected);
  set(ImGuiCol_HeaderHovered, lighter);
  set(ImGuiCol_HeaderActive, lightest);
  set(ImGuiCol_ScrollbarBg, IM_COL32_BLACK_TRANS);
  set(ImGuiCol_ScrollbarGrab, lighter);
  set(ImGuiCol_ScrollbarGrabHovered, lightest);
  set(ImGuiCol_ScrollbarGrabActive, dimText);
  set(ImGuiCol_DragDropTarget, accent);
  set(ImGuiCol_TextSelectedBg, mix(panel, accent, 0.45f));
  set(ImGuiCol_ModalWindowDimBg, IM_COL32(0, 0, 0, 150));
}

ImU32 mix(ImU32 first, ImU32 second, float amount) {
  return ImGui::ColorConvertFloat4ToU32(ImLerp(rgba(first), rgba(second), amount));
}

ImU32 fade(ImU32 color, float amount) {
  ImVec4 faded = rgba(color);
  faded.w *= amount;
  return ImGui::ColorConvertFloat4ToU32(faded);
}

void drawText(ImVec2 at, std::string_view content, const TextStyle& style, Align align,
              float maxWidth) {
  ImFont* font = style.font ? style.font : ImGui::GetFont();
  const char* begin = content.data();
  const char* end = begin + content.size();
  const auto width = [&](float size) {
    return font->CalcTextSizeA(size, FLT_MAX, 0.0f, begin, end).x;
  };

  constexpr float smallest = 0.72f;
  float size = style.size;
  if (maxWidth > 0.0f && width(size) > maxWidth) {
    size = std::max(smallest * size, size * maxWidth / width(size));
    at.y += 0.5f * (style.size - size);
  }
  float textWidth = width(size);
  const bool isCut = maxWidth > 0.0f && textWidth > maxWidth + 1.0f;
  if (isCut) textWidth = maxWidth;
  if (align == Align::center) at.x -= 0.5f * textWidth;
  if (align == Align::right) at.x -= textWidth;
  // Between pixels, letters are blurred.
  at = {ImFloor(at.x), ImFloor(at.y)};
  const ImVec4 clip{at.x, at.y, at.x + maxWidth, at.y + 2.0f * size};
  ImGui::GetWindowDrawList()->AddText(font, size, at, ImGui::GetColorU32(style.color), begin, end,
                                      0.0f, isCut ? &clip : nullptr);
}

void drawGradient(ImVec2 from, ImVec2 to, ImU32 top, ImU32 bottom, float rounding) {
  drawShaded(from.y, to.y, top, bottom, [&](ImDrawList* list, ImU32 white) {
    list->AddRectFilled(from, to, white, rounding);
  });
}

void drawGradientCircle(ImVec2 center, float radius, ImU32 top, ImU32 bottom) {
  drawShaded(center.y - radius, center.y + radius, top, bottom,
             [&](ImDrawList* list, ImU32 white) { list->AddCircleFilled(center, radius, white); });
}

void drawShadow(ImVec2 from, ImVec2 to, float rounding) {
  // Many faint layers look like one soft one.
  constexpr int layers = 7;
  for (int i = 0; i < layers; i++) {
    const float size = 2.0f * static_cast<float>(i);
    ImGui::GetWindowDrawList()->AddRectFilled(
        {from.x - size, from.y - size + 6.0f}, {to.x + size, to.y + size + 6.0f},
        ImGui::GetColorU32(IM_COL32(0, 0, 0, 20)), rounding + size);
  }
}

void drawGlow(ImVec2 center, float radius, ImU32 color) {
  constexpr int layers = 6;
  for (int i = layers; i > 0; i--) {
    const float size = radius * static_cast<float>(i) / static_cast<float>(layers);
    ImGui::GetWindowDrawList()->AddCircleFilled(center, size, ImGui::GetColorU32(color, 0.10f));
  }
}

void heading(std::string_view content) {
  const ImVec2 at = ImGui::GetCursorScreenPos();
  drawText(at, content, {.font = fonts().display, .size = 16.0f, .color = dimText});
  ImGui::Dummy({0.0f, 18.0f});
}

void warning(std::string_view content) {
  ImGui::PushStyleColor(ImGuiCol_Text, bad);
  ImGui::PushTextWrapPos(0.0f);
  ImGui::TextUnformatted(content.data(), content.data() + content.size());
  ImGui::PopTextWrapPos();
  ImGui::PopStyleColor();
}

float tipIndent() { return ImGui::CalcTextSize("Tip:").x + ImGui::GetStyle().ItemSpacing.x; }

void tip(std::string_view content) {
  ImGui::PushStyleColor(ImGuiCol_Text, accent);
  ImGui::TextUnformatted("Tip:");
  ImGui::PopStyleColor();
  ImGui::SameLine(0.0f, ImGui::GetStyle().ItemSpacing.x);
  ImGui::PushTextWrapPos(0.0f);
  ImGui::TextUnformatted(content.data(), content.data() + content.size());
  ImGui::PopTextWrapPos();
}

bool mainButton(const char* label, ImU32 color, ImVec2 size) {
  ImGui::PushStyleColor(ImGuiCol_Button, color);
  ImGui::PushStyleColor(ImGuiCol_ButtonHovered, mix(color, IM_COL32_WHITE, 0.15f));
  ImGui::PushStyleColor(ImGuiCol_ButtonActive, mix(color, IM_COL32_WHITE, 0.30f));
  ImGui::PushStyleColor(ImGuiCol_Text, background);
  const bool clicked = ImGui::Button(label, size);
  ImGui::PopStyleColor(4);
  return clicked;
}

}  // namespace amp::theme
