#include "pedalboard_window.h"

#include <raylib.h>

#include <algorithm>
#include <cmath>
#include <format>
#include <stdexcept>
#include <utility>

#include "board/placement.h"
#include "gui/looper_controls.h"
#include "imgui.h"
#include "rlImGui.h"
#include "theme.h"

namespace amp {

namespace {

constexpr float sidebarWidth = 260.0f;
constexpr double housekeepingSeconds = 2.0;

// How many lines the first tip takes up below the board, if there is one.
float tipLines(const std::vector<std::string>& tips) {
  if (tips.empty()) return 0.0f;
  const float width = ImGui::GetContentRegionAvail().x - theme::tipIndent();
  const float height = ImGui::CalcTextSize(tips.front().c_str(), nullptr, false, width).y;
  return std::round(height / ImGui::GetTextLineHeight());
}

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
      boardView_(engine.chain(), library, edits_),
      tunerPanel_(engine, stream_.sampleRate, findTuning(settings_.tuning)),
      levelPanel_(engine, stream_.sampleRate) {
  SetTraceLogLevel(LOG_WARNING);
  SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_VSYNC_HINT | FLAG_MSAA_4X_HINT);
  InitWindow(1280, 760, "Amp Playground");
  if (!IsWindowReady()) throw std::runtime_error("The window needs a computer with OpenGL 3.3.");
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

  handleKeys();

  ImGui::SetNextWindowPos({0, 0});
  ImGui::SetNextWindowSize(ImGui::GetIO().DisplaySize);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
  ImGui::Begin("board", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove);
  ImGui::PopStyleVar();

  levelBar_.draw(sidebarWidth);
  ImGui::Dummy({0, 2});

  const std::vector<Problem> problems = this->problems();
  // One at a time: with that one sorted out, the next one shows up.
  const std::vector<std::string> tips =
      page_ == Page::board ? orderTipsFor(engine_.chain()) : std::vector<std::string>();
  const auto lines = static_cast<float>(1 + problems.size()) + tipLines(tips);
  const float spacing = ImGui::GetStyle().ItemSpacing.y;
  const float height =
      ImGui::GetContentRegionAvail().y - lines * ImGui::GetTextLineHeightWithSpacing();
  const float presetHeight = std::max(200.0f, 0.38f * (height - spacing));
  ImGui::BeginGroup();
  presetPanel_.draw(sidebarWidth, presetHeight);
  libraryPanel_.draw(sidebarWidth, height - spacing - presetHeight, engine_.chain());
  ImGui::EndGroup();

  ImGui::SameLine();
  ImGui::BeginGroup();
  const float top = ImGui::GetCursorPosY();
  drawBoardHeader();
  const float boardHeight = height - (ImGui::GetCursorPosY() - top);
  switch (page_) {
    case Page::board:
      boardView_.draw(boardHeight, settings_.controls);
      break;
    case Page::tuner:
      if (tunerPanel_.draw(boardHeight, GetTime(), GetFrameTime())) {
        settings_.tuning = tunerPanel_.tuning().name;
        saveSettings(settingsFile(), settings_);
      }
      break;
    case Page::level:
      levelPanel_.draw(boardHeight, GetTime());
      break;
  }
  ImGui::EndGroup();

  for (const Problem& problem : problems) {
    theme::warning(std::format("{}: {}", problem.place, problem.message));
  }
  if (!tips.empty()) theme::tip(tips.front());
  drawStatus();
  ImGui::End();

  rlImGuiEnd();
  EndDrawing();

  edits_.apply();
}

void PedalboardWindow::handleKeys() {
  if (ImGui::GetIO().WantTextInput) return;
  if (ImGui::IsKeyPressed(ImGuiKey_Space, false)) engine_.setMuted(!engine_.isMuted());
  if (ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopup)) return;
  if (ImGui::IsKeyPressed(ImGuiKey_T, false)) show(Page::tuner);
  if (ImGui::IsKeyPressed(ImGuiKey_L, false)) show(Page::level);
  if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) show(Page::board);
  if (page_ != Page::board) return;  // what the looper does should be seen
  for (std::size_t slot = 0; slot < engine_.chain().size(); slot++) {
    if (auto* looper = dynamic_cast<Looper*>(&engine_.chain().at(slot))) {
      handleLooperKeys(*looper);
      break;  // there are only so many keys
    }
  }
}

// Showing what is already there goes back to the board.
void PedalboardWindow::show(Page page) {
  page_ = page_ == page ? Page::board : page;
  if (page_ == Page::level) levelPanel_.start(GetTime());
}

void PedalboardWindow::drawBoardHeader() {
  constexpr ImVec2 choiceSize{170.0f, 28.0f};
  constexpr float tunerWidth = 80.0f;
  constexpr float levelWidth = 80.0f;
  const ImVec2 corner = ImGui::GetCursorScreenPos();
  const float width = ImGui::GetContentRegionAvail().x;
  const bool isNamed = !session_.name().empty();
  theme::drawText({corner.x + 4.0f, corner.y}, isNamed ? session_.name() : "New board",
                  {.font = theme::fonts().display,
                   .size = 25.0f,
                   .color = isNamed ? theme::text : theme::dimText},
                  theme::Align::left, width - choiceSize.x - tunerWidth - levelWidth - 130.0f);
  const float choiceX = corner.x + width - choiceSize.x;
  const float tunerX = choiceX - 10.0f - tunerWidth;
  const float levelX = tunerX - 10.0f - levelWidth;
  if (isNamed && session_.isChanged()) {
    theme::drawText({levelX - 16.0f, corner.y + 5.0f}, "changed",
                    {.size = 16.0f, .color = theme::accent}, theme::Align::right);
  }

  ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 0.5f * choiceSize.y);
  ImGui::PushFont(theme::fonts().bold, 15.0f);
  const auto pageButton = [&](Page page, const char* label, float x, float buttonWidth) {
    ImGui::SetCursorScreenPos({x, corner.y});
    const ImVec2 size{buttonWidth, choiceSize.y};
    if (page_ == page ? theme::mainButton(label, theme::accent, size)
                      : ImGui::Button(label, size)) {
      show(page);
    }
  };
  pageButton(Page::level, "Level", levelX, levelWidth);
  ImGui::PopFont();
  ImGui::SetItemTooltip(page_ == Page::level
                            ? "Back to the pedals (L)"
                            : "How far to turn the gain of the audio interface (L)");
  ImGui::PushFont(theme::fonts().bold, 15.0f);
  pageButton(Page::tuner, "Tuner", tunerX, tunerWidth);
  ImGui::PopFont();
  ImGui::PopStyleVar();
  ImGui::SetItemTooltip(page_ == Page::tuner ? "Back to the pedals (T)" : "Tune the guitar (T)");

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
