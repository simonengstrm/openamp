#include "pedalboard_window.h"

#include <raylib.h>

#include <algorithm>
#include <format>
#include <string>
#include <string_view>
#include <utility>

#include "imgui.h"
#include "rlImGui.h"

namespace amp {

namespace {

constexpr float minPedalWidth = 185.0f;

constexpr float meterFloorDb = -80.0f;
constexpr float meterFallDbPerSecond = 30.0f;
constexpr double meterHoldSeconds = 2.0;
// Where hard strumming should peak: well above the noise, safely below clipping.
constexpr float sweetSpotFromDb = -12.0f;
constexpr float sweetSpotToDb = -6.0f;

constexpr ImU32 meterBackground = IM_COL32(22, 28, 38, 255);
constexpr ImU32 meterSweetSpot = IM_COL32(44, 66, 66, 255);
constexpr ImU32 meterGood = IM_COL32(79, 168, 151, 255);
constexpr ImU32 meterHot = IM_COL32(217, 162, 74, 255);
constexpr ImU32 meterClipping = IM_COL32(224, 108, 117, 255);
constexpr ImVec4 warningText{0.88f, 0.42f, 0.46f, 1.0f};

ImU32 meterColor(float db) {
  if (db > -1.0f) return meterClipping;
  return db > sweetSpotToDb ? meterHot : meterGood;
}

// printf format for a slider, with as many decimals as the range deserves.
std::string knobFormat(const KnobSpec& spec) {
  const float range = spec.max - spec.min;
  std::string format = range >= 200.0f ? "%.0f" : range >= 20.0f ? "%.1f" : "%.2f";
  if (!spec.unit.empty()) format += " " + spec.unit;
  return format;
}

void applyStyle() {
  ImGui::StyleColorsDark();
  ImGuiStyle& style = ImGui::GetStyle();
  style.WindowPadding = {16, 14};
  style.FramePadding = {8, 5};
  style.ItemSpacing = {10, 8};
  style.FrameRounding = 4;
  style.ChildRounding = 6;
  style.GrabRounding = 4;
  style.Colors[ImGuiCol_WindowBg] = {0.043f, 0.055f, 0.078f, 1.0f};
  style.Colors[ImGuiCol_ChildBg] = {0.075f, 0.094f, 0.130f, 1.0f};
  style.Colors[ImGuiCol_FrameBg] = {0.13f, 0.17f, 0.23f, 1.0f};
  style.Colors[ImGuiCol_SliderGrab] = {0.44f, 0.84f, 0.71f, 0.55f};
  style.Colors[ImGuiCol_SliderGrabActive] = {0.60f, 0.95f, 0.83f, 0.75f};
  style.Colors[ImGuiCol_FrameBgHovered] = {0.16f, 0.22f, 0.29f, 1.0f};
  style.Colors[ImGuiCol_FrameBgActive] = {0.18f, 0.25f, 0.33f, 1.0f};
  style.Colors[ImGuiCol_Button] = {0.16f, 0.22f, 0.29f, 1.0f};
  style.Colors[ImGuiCol_ButtonHovered] = {0.22f, 0.31f, 0.40f, 1.0f};
  style.Colors[ImGuiCol_ButtonActive] = {0.28f, 0.40f, 0.50f, 1.0f};
  style.Colors[ImGuiCol_CheckMark] = {0.44f, 0.84f, 0.71f, 1.0f};
}

}  // namespace

PedalboardWindow::PedalboardWindow(Engine& engine, script::ScriptFolder& scripts,
                                   const AudioIO& audio, StreamDescription stream)
    : engine_(engine), scripts_(scripts), audio_(audio), stream_(std::move(stream)) {
  SetTraceLogLevel(LOG_WARNING);
  SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_VSYNC_HINT);
  InitWindow(1280, 540, "Amp Playground");
  // Wide enough for the built-in pedals and the examples, if the screen is.
  const int monitor = GetCurrentMonitor();
  SetWindowSize(std::min(1600, GetMonitorWidth(monitor) - 80), 540);
  const Vector2 corner = GetMonitorPosition(monitor);
  SetWindowPosition(static_cast<int>(corner.x) + (GetMonitorWidth(monitor) - GetScreenWidth()) / 2,
                    static_cast<int>(corner.y) + (GetMonitorHeight(monitor) - GetScreenHeight()) / 2);
  SetWindowMinSize(760, 400);
  SetTargetFPS(60);
  SetExitKey(KEY_NULL);  // Escape should not end a jam

  rlImGuiBeginInitImGui();
  ImGui::GetIO().IniFilename = nullptr;
  if (constexpr const char* font = "C:/Windows/Fonts/segoeui.ttf"; FileExists(font)) {
    // rlImGui has already added its own font, which stays the default otherwise.
    ImGui::GetIO().FontDefault = ImGui::GetIO().Fonts->AddFontFromFileTTF(font, 18.0f);
  }
  applyStyle();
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

  const Meters meters = engine_.readMeters();
  const double now = GetTime();
  const float elapsed = GetFrameTime();
  input_.update(meters.inputPeak, now, elapsed);
  output_.update(meters.outputPeak, now, elapsed);
  limiterDb_ = std::min(gainToDb(meters.limiterGain), limiterDb_ + meterFallDbPerSecond * elapsed);

  BeginDrawing();
  ClearBackground(BLACK);
  rlImGuiBegin();

  if (ImGui::IsKeyPressed(ImGuiKey_Space, false) && !ImGui::GetIO().WantTextInput) {
    engine_.setMuted(!engine_.isMuted());
  }

  ImGui::SetNextWindowPos({0, 0});
  ImGui::SetNextWindowSize(ImGui::GetIO().DisplaySize);
  ImGui::Begin("board", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove);

  drawLevels();
  ImGui::Dummy({0, 4});

  const auto lines = static_cast<float>(1 + scripts_.problems().size());
  drawBoard(ImGui::GetContentRegionAvail().y - lines * ImGui::GetTextLineHeightWithSpacing() - 4);
  drawProblems();
  drawStatus();
  ImGui::End();

  rlImGuiEnd();
  EndDrawing();
}

void PedalboardWindow::Meter::update(float peak, double now, float elapsed) {
  const float db = gainToDb(peak);
  barDb = std::max(db, barDb - meterFallDbPerSecond * elapsed);
  if (db >= heldDb || now - heldSince > meterHoldSeconds) {
    heldDb = db >= heldDb ? db : barDb;
    heldSince = now;
  }
}

void PedalboardWindow::Meter::draw(const char* label, float width) const {
  ImGui::AlignTextToFramePadding();
  ImGui::TextUnformatted(label);
  ImGui::SameLine(70);

  const ImVec2 origin = ImGui::GetCursorScreenPos();
  const float height = ImGui::GetFrameHeight();
  const auto x = [&](float db) {
    return origin.x + width * std::clamp(1.0f - db / meterFloorDb, 0.0f, 1.0f);
  };
  ImDrawList* draw = ImGui::GetWindowDrawList();
  const auto fill = [&](float fromX, float toX, ImU32 color) {
    draw->AddRectFilled({fromX, origin.y}, {toX, origin.y + height}, color, 3.0f);
  };
  fill(origin.x, origin.x + width, meterBackground);
  fill(x(sweetSpotFromDb), x(sweetSpotToDb), meterSweetSpot);
  fill(origin.x, x(barDb), meterColor(barDb));
  if (heldDb > meterFloorDb) fill(x(heldDb) - 2.0f, x(heldDb), meterColor(heldDb));
  ImGui::Dummy({width, height});

  ImGui::SameLine();
  ImGui::AlignTextToFramePadding();
  if (heldDb > meterFloorDb) {
    ImGui::Text("%.0f dB%s", heldDb, heldDb > -1.0f ? "  too hot" : "");
  } else {
    ImGui::TextDisabled("silent");
  }
}

void PedalboardWindow::drawLevels() {
  const float meterWidth = ImGui::GetContentRegionAvail().x * 0.5f;
  ImGui::BeginGroup();
  input_.draw("Input", meterWidth);
  output_.draw("Output", meterWidth);
  ImGui::EndGroup();

  ImGui::SameLine(meterWidth + 210);
  ImGui::BeginGroup();
  const bool muted = engine_.isMuted();
  ImGui::PushStyleColor(ImGuiCol_Button,
                        muted ? ImVec4{0.55f, 0.22f, 0.25f, 1.0f} : ImVec4{0.16f, 0.42f, 0.36f, 1.0f});
  if (ImGui::Button(muted ? "MUTED  (space)" : "LIVE  (space)",
                    {ImGui::GetContentRegionAvail().x, 0})) {
    engine_.setMuted(!muted);
  }
  ImGui::PopStyleColor();

  ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - 70);
  if (ImGui::SliderFloat("volume", &gainDb_, -40.0f, 40.0f, "%.1f dB",
                         ImGuiSliderFlags_AlwaysClamp)) {
    engine_.setGainDb(gainDb_);
  }
  if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) engine_.setGainDb(gainDb_ = 0.0f);
  ImGui::EndGroup();
}

// All pedals side by side, scrolling sideways once they no longer fit.
void PedalboardWindow::drawBoard(float height) {
  PedalChain& chain = engine_.chain();
  const float spacing = ImGui::GetStyle().ItemSpacing.x;
  const auto count = static_cast<float>(chain.size());

  ImGui::PushStyleColor(ImGuiCol_ChildBg, ImGui::GetStyleColorVec4(ImGuiCol_WindowBg));
  ImGui::BeginChild("pedals", {0, height}, ImGuiChildFlags_None,
                    ImGuiWindowFlags_HorizontalScrollbar);
  ImGui::PopStyleColor();
  const float width =
      std::max(minPedalWidth, (ImGui::GetContentRegionAvail().x - spacing * (count - 1)) / count);
  for (std::size_t slot = 0; slot < chain.size(); slot++) {
    if (slot > 0) ImGui::SameLine();
    drawPedal(slot, width);
  }
  ImGui::EndChild();
}

void PedalboardWindow::drawPedal(std::size_t slot, float width) {
  PedalChain& chain = engine_.chain();
  Pedal& pedal = chain.at(slot);
  bool enabled = pedal.isEnabled();

  ImGui::PushID(&pedal);
  ImGui::BeginChild("pedal", {width, ImGui::GetContentRegionAvail().y}, ImGuiChildFlags_Borders);

  if (ImGui::Checkbox(pedal.name().c_str(), &enabled)) pedal.setEnabled(enabled);

  // Moving a pedal redraws the panels in their new order from the next frame.
  const float arrow = ImGui::GetFrameHeight();
  ImGui::SameLine(ImGui::GetWindowWidth() - 2 * arrow - 22);
  ImGui::BeginDisabled(slot == 0);
  const bool moveLeft = ImGui::ArrowButton("left", ImGuiDir_Left);
  ImGui::EndDisabled();
  ImGui::SameLine(0, 4);
  ImGui::BeginDisabled(slot + 1 == chain.size());
  const bool moveRight = ImGui::ArrowButton("right", ImGuiDir_Right);
  ImGui::EndDisabled();
  ImGui::Separator();

  if (pedal.hasFailed()) {
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextColored(warningText,
                       "Stopped: the result was infinite or not a number. Switch off and on to "
                       "retry.");
    ImGui::PopTextWrapPos();
  }

  if (!enabled) ImGui::PushStyleVar(ImGuiStyleVar_Alpha, 0.5f);
  for (std::size_t i = 0; i < pedal.knobs().size(); i++) {
    const KnobSpec& spec = pedal.knobs()[i];
    float value = pedal.knob(i);
    ImGui::TextUnformatted(spec.name.c_str());
    ImGui::SetNextItemWidth(-1);
    ImGui::PushID(static_cast<int>(i));
    const ImGuiSliderFlags flags =
        ImGuiSliderFlags_AlwaysClamp | (spec.logarithmic ? ImGuiSliderFlags_Logarithmic : 0);
    if (ImGui::SliderFloat("##knob", &value, spec.min, spec.max, knobFormat(spec).c_str(), flags)) {
      pedal.setKnob(i, value);
    }
    if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) pedal.setKnob(i, spec.initial);
    ImGui::PopID();
  }
  if (!enabled) ImGui::PopStyleVar();

  ImGui::EndChild();
  ImGui::PopID();

  if (moveLeft) chain.swap(slot, slot - 1);
  if (moveRight) chain.swap(slot, slot + 1);
}

void PedalboardWindow::drawProblems() const {
  for (const script::ScriptFolder::Problem& problem : scripts_.problems()) {
    const std::string place =
        problem.line > 0 ? std::format("{}, line {}", problem.file, problem.line) : problem.file;
    ImGui::TextColored(warningText, "%s: %s", place.c_str(), problem.message.c_str());
  }
}

void PedalboardWindow::drawStatus() {
  const StreamStats stats = audio_.stats();
  if (!audio_.isActive()) {
    ImGui::TextColored(warningText, "The audio stream has stopped. Was the device unplugged?");
    return;
  }
  // Warnings first: the rest may not fit in a narrow window.
  if (const unsigned dropouts = stats.inputDropouts + stats.outputDropouts; dropouts > 0) {
    ImGui::TextColored(warningText, "%u dropouts", dropouts);
    ImGui::SameLine();
  }
  if (limiterDb_ < -0.5f) {
    ImGui::TextColored(warningText, "limiting %.0f dB", limiterDb_);
    ImGui::SameLine();
  }
  ImGui::TextDisabled(
      "%s", std::format("{}, {:.0f} Hz, {} frames, {:.1f} ms  |  signal flows left to right, "
                        "right-click resets a knob",
                        stream_.outputName, stream_.sampleRate, stream_.bufferFrames,
                        1000.0 * (stream_.reportedInputLatency + stream_.reportedOutputLatency))
                .c_str());
}

}  // namespace amp
