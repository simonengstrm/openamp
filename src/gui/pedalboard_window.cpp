#include "pedalboard_window.h"

#include <raylib.h>

#include <algorithm>
#include <format>
#include <utility>

#include "imgui.h"
#include "rlImGui.h"
#include "theme.h"

namespace amp {

namespace {

constexpr float sidebarWidth = 260.0f;
constexpr double housekeepingSeconds = 2.0;

}  // namespace

PedalboardWindow::PedalboardWindow(Engine& engine, script::ScriptFolder& scripts,
                                   CabinetFolder& cabinets, const PedalLibrary& library,
                                   PresetFolder& presets, Session& session, const AudioIO& audio,
                                   StreamDescription stream)
    : engine_(engine),
      scripts_(scripts),
      cabinets_(cabinets),
      presets_(presets),
      session_(session),
      audio_(audio),
      stream_(std::move(stream)),
      settings_(loadSettings(settingsFile())),
      edits_(engine.chain(), library),
      levelBar_(engine),
      presetPanel_(session, presets),
      libraryPanel_(library, edits_),
      boardView_(engine.chain(), library, edits_) {
  SetTraceLogLevel(LOG_WARNING);
  SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_VSYNC_HINT | FLAG_MSAA_4X_HINT);
  InitWindow(1280, 760, "Amp Playground");
  const int monitor = GetCurrentMonitor();
  // Enough for two rows of pedals.
  SetWindowSize(std::min(1600, GetMonitorWidth(monitor) - 80),
                std::min(900, GetMonitorHeight(monitor) - 120));
  const Vector2 corner = GetMonitorPosition(monitor);
  SetWindowPosition(
      static_cast<int>(corner.x) + (GetMonitorWidth(monitor) - GetScreenWidth()) / 2,
      static_cast<int>(corner.y) + (GetMonitorHeight(monitor) - GetScreenHeight()) / 2);
  SetWindowMinSize(860, 560);
  SetTargetFPS(60);
  SetExitKey(KEY_NULL);  // Escape should not end a jam

  rlImGuiBeginInitImGui();
  ImGui::GetIO().IniFilename = nullptr;
  theme::apply();
  rlImGuiEndInitImGui();
}

PedalboardWindow::~PedalboardWindow() {
  rlImGuiShutdown();
  CloseWindow();
}

bool PedalboardWindow::shouldClose() const { return WindowShouldClose(); }

void PedalboardWindow::drawFrame() {
  scripts_.poll();
  engine_.chain().collectGarbage();
  if (GetTime() >= nextHousekeeping_) {
    nextHousekeeping_ = GetTime() + housekeepingSeconds;
    presets_.refresh();  // files can come and go without us
    cabinets_.refresh();
    session_.store();  // in case we go without warning
  }
  levelBar_.update(GetTime(), GetFrameTime());

  BeginDrawing();
  ClearBackground(BLACK);
  rlImGuiBegin();

  if (ImGui::IsKeyPressed(ImGuiKey_Space, false) && !ImGui::GetIO().WantTextInput) {
    engine_.setMuted(!engine_.isMuted());
  }

  ImGui::SetNextWindowPos({0, 0});
  ImGui::SetNextWindowSize(ImGui::GetIO().DisplaySize);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
  ImGui::Begin("board", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove);
  ImGui::PopStyleVar();

  levelBar_.draw(sidebarWidth);
  ImGui::Dummy({0, 2});

  const std::vector<Problem> problems = this->problems();
  const auto lines = static_cast<float>(1 + problems.size());
  const float spacing = ImGui::GetStyle().ItemSpacing.y;
  const float height =
      ImGui::GetContentRegionAvail().y - lines * ImGui::GetTextLineHeightWithSpacing();
  const float presetHeight = std::max(200.0f, 0.38f * (height - spacing));
  ImGui::BeginGroup();
  presetPanel_.draw(sidebarWidth, presetHeight);
  libraryPanel_.draw(sidebarWidth, height - spacing - presetHeight, engine_.chain().size());
  ImGui::EndGroup();

  ImGui::SameLine();
  ImGui::BeginGroup();
  const float top = ImGui::GetCursorPosY();
  drawBoardHeader();
  boardView_.draw(height - (ImGui::GetCursorPosY() - top), settings_.controls);
  ImGui::EndGroup();

  for (const Problem& problem : problems) {
    theme::warning(std::format("{}: {}", problem.place, problem.message));
  }
  drawStatus();
  ImGui::End();

  rlImGuiEnd();
  EndDrawing();

  edits_.apply();
}

void PedalboardWindow::drawBoardHeader() {
  constexpr ImVec2 choiceSize{170.0f, 28.0f};
  const ImVec2 corner = ImGui::GetCursorScreenPos();
  const float width = ImGui::GetContentRegionAvail().x;
  const bool isNamed = !session_.name().empty();
  theme::drawText({corner.x + 4.0f, corner.y}, isNamed ? session_.name() : "New board",
                  {.font = theme::fonts().display,
                   .size = 25.0f,
                   .color = isNamed ? theme::text : theme::dimText},
                  theme::Align::left, width - choiceSize.x - 110.0f);
  const float choiceX = corner.x + width - choiceSize.x;
  if (isNamed && session_.isChanged()) {
    theme::drawText({choiceX - 16.0f, corner.y + 5.0f}, "changed",
                    {.size = 16.0f, .color = theme::accent}, theme::Align::right);
  }

  ImGui::SetCursorScreenPos({choiceX, corner.y});
  const auto controls = static_cast<widgets::ControlStyle>(widgets::choice(
      "controls", static_cast<int>(settings_.controls), {"Knobs", "Sliders"}, choiceSize));
  if (controls != settings_.controls) {
    settings_.controls = controls;
    saveSettings(settingsFile(), settings_);
  }
}

std::vector<PedalboardWindow::Problem> PedalboardWindow::problems() const {
  std::vector<Problem> all;
  for (const script::ScriptFolder::Problem& problem : scripts_.problems()) {
    all.push_back(
        {problem.line > 0 ? std::format("{}, line {}", problem.file, problem.line) : problem.file,
         problem.message});
  }
  for (const CabinetFolder::Problem& problem : cabinets_.problems()) {
    all.push_back({problem.file, problem.message});
  }
  return all;
}

void PedalboardWindow::drawStatus() {
  if (!audio_.isActive()) {
    theme::warning("The audio stream has stopped. Was the device unplugged?");
    return;
  }
  // Warnings first: the rest may not fit in a narrow window.
  const StreamStats stats = audio_.stats();
  const auto warn = [](const std::string& text) {
    theme::warning(text);
    ImGui::SameLine();
  };
  if (const unsigned dropouts = stats.inputDropouts + stats.outputDropouts; dropouts > 0) {
    warn(std::format("{} dropouts", dropouts));
  }
  if (levelBar_.limiterDb() < -0.5f) warn(std::format("limiting {:.0f} dB", levelBar_.limiterDb()));
  // Dropouts are not far away from here.
  if (stats.load > 0.75) {
    warn(std::format("these pedals keep the computer {:.0f}% busy", 100.0 * stats.load));
  }
  ImGui::TextDisabled(
      "%s", std::format("{}, {:.0f} Hz, {} frames, {:.1f} ms", stream_.outputName,
                        stream_.sampleRate, stream_.bufferFrames,
                        1000.0 * (stream_.reportedInputLatency + stream_.reportedOutputLatency))
                .c_str());

  const char* help = "Shift: finer    Double-click: type a value    Right-click: reset";
  const float helpWidth = ImGui::CalcTextSize(help).x;
  ImGui::SameLine();
  if (const float space = ImGui::GetContentRegionAvail().x; space > helpWidth) {
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + space - helpWidth);
    ImGui::TextDisabled("%s", help);
  } else {
    ImGui::NewLine();
  }
}

}  // namespace amp
