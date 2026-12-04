#include "message_window.h"

#include <raylib.h>

#include "imgui.h"
#include "rlImGui.h"
#include "theme.h"

namespace amp {

void showMessage(const std::string& title, const std::string& text) {
  SetTraceLogLevel(LOG_WARNING);
  SetConfigFlags(FLAG_VSYNC_HINT);
  InitWindow(620, 300, "Amp Playground");
  if (!IsWindowReady()) return;  // it is on the terminal as well
  SetTargetFPS(60);
  rlImGuiBeginInitImGui();
  ImGui::GetIO().IniFilename = nullptr;
  theme::apply();
  rlImGuiEndInitImGui();

  bool isDone = false;
  while (!isDone && !WindowShouldClose()) {
    BeginDrawing();
    ClearBackground(BLACK);
    rlImGuiBegin();
    ImGui::SetNextWindowPos({0, 0});
    ImGui::SetNextWindowSize(ImGui::GetIO().DisplaySize);
    ImGui::Begin("message", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove);
    theme::drawText(ImGui::GetCursorScreenPos(), title,
                    {.font = theme::fonts().display, .size = 26.0f, .color = theme::accent});
    ImGui::Dummy({0, 34});
    ImGui::TextWrapped("%s", text.c_str());
    ImGui::SetCursorPosY(ImGui::GetWindowHeight() - 50.0f);
    isDone = theme::mainButton("Close", theme::accent, {110, 0});
    ImGui::End();
    rlImGuiEnd();
    EndDrawing();
  }
  rlImGuiShutdown();
  CloseWindow();
}

}  // namespace amp
