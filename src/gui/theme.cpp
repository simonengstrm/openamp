#include "theme.h"

namespace amp::theme {

void apply() {
  ImGui::StyleColorsDark();
  ImGuiStyle& style = ImGui::GetStyle();
  style.WindowPadding = {16, 14};
  style.FramePadding = {8, 5};
  style.ItemSpacing = {10, 8};
  style.FrameRounding = 4;
  style.ChildRounding = 6;
  style.PopupRounding = 6;
  style.GrabRounding = 4;
  style.Colors[ImGuiCol_WindowBg] = {0.043f, 0.055f, 0.078f, 1.0f};
  style.Colors[ImGuiCol_ChildBg] = {0.075f, 0.094f, 0.130f, 1.0f};
  style.Colors[ImGuiCol_PopupBg] = {0.094f, 0.118f, 0.161f, 1.0f};
  style.Colors[ImGuiCol_TitleBgActive] = {0.094f, 0.118f, 0.161f, 1.0f};
  style.Colors[ImGuiCol_FrameBg] = {0.13f, 0.17f, 0.23f, 1.0f};
  style.Colors[ImGuiCol_SliderGrab] = {0.44f, 0.84f, 0.71f, 0.55f};
  style.Colors[ImGuiCol_SliderGrabActive] = {0.60f, 0.95f, 0.83f, 0.75f};
  style.Colors[ImGuiCol_FrameBgHovered] = {0.16f, 0.22f, 0.29f, 1.0f};
  style.Colors[ImGuiCol_FrameBgActive] = {0.18f, 0.25f, 0.33f, 1.0f};
  style.Colors[ImGuiCol_Button] = {0.16f, 0.22f, 0.29f, 1.0f};
  style.Colors[ImGuiCol_ButtonHovered] = {0.22f, 0.31f, 0.40f, 1.0f};
  style.Colors[ImGuiCol_ButtonActive] = {0.28f, 0.40f, 0.50f, 1.0f};
  style.Colors[ImGuiCol_Header] = {0.14f, 0.30f, 0.28f, 1.0f};
  style.Colors[ImGuiCol_HeaderHovered] = {0.16f, 0.22f, 0.29f, 1.0f};
  style.Colors[ImGuiCol_HeaderActive] = {0.22f, 0.31f, 0.40f, 1.0f};
  style.Colors[ImGuiCol_CheckMark] = {0.44f, 0.84f, 0.71f, 1.0f};
  style.Colors[ImGuiCol_ModalWindowDimBg] = {0.0f, 0.0f, 0.0f, 0.55f};
  style.Colors[ImGuiCol_DragDropTarget] = {0.44f, 0.84f, 0.71f, 1.0f};
}

}  // namespace amp::theme
