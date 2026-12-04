#include "pedalboard_window.h"

#include <raylib.h>

#include <algorithm>
#include <format>
#include <string>
#include <string_view>
#include <utility>

#include "imgui.h"
#include "rlImGui.h"
#include "theme.h"

namespace amp {

namespace {

constexpr float minPedalWidth = 185.0f;
constexpr float maxPedalWidth = 260.0f;
constexpr float sidebarWidth = 260.0f;
constexpr double housekeepingSeconds = 2.0;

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

// What is being dragged. A pedal on the board is its slot (std::size_t), one from
// the library its type (text without a terminator).
constexpr const char* slotPayload = "slot";
constexpr const char* typePayload = "type";

// Two columns of dots, which look like something to hold on to.
void drawGrip(ImVec2 corner, float height) {
  for (int i = 0; i < 6; i++) {
    const ImVec2 dot{corner.x + 4.0f + 6.0f * static_cast<float>(i % 2),
                     corner.y + 0.5f * height + 6.0f * static_cast<float>(i / 2 - 1)};
    ImGui::GetWindowDrawList()->AddCircleFilled(dot, 1.5f, theme::grip);
  }
}

}  // namespace

PedalboardWindow::PedalboardWindow(Engine& engine, script::ScriptFolder& scripts,
                                   const PedalLibrary& library, PresetFolder& presets,
                                   Session& session, const AudioIO& audio, StreamDescription stream)
    : engine_(engine),
      scripts_(scripts),
      library_(library),
      presets_(presets),
      session_(session),
      audio_(audio),
      stream_(std::move(stream)),
      presetPanel_(session, presets) {
  SetTraceLogLevel(LOG_WARNING);
  SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_VSYNC_HINT);
  InitWindow(1280, 680, "Amp Playground");
  const int monitor = GetCurrentMonitor();
  SetWindowSize(std::min(1600, GetMonitorWidth(monitor) - 80),
                std::min(720, GetMonitorHeight(monitor) - 120));
  const Vector2 corner = GetMonitorPosition(monitor);
  SetWindowPosition(
      static_cast<int>(corner.x) + (GetMonitorWidth(monitor) - GetScreenWidth()) / 2,
      static_cast<int>(corner.y) + (GetMonitorHeight(monitor) - GetScreenHeight()) / 2);
  SetWindowMinSize(860, 560);
  SetTargetFPS(60);
  SetExitKey(KEY_NULL);  // Escape should not end a jam

  rlImGuiBeginInitImGui();
  ImGui::GetIO().IniFilename = nullptr;
  if (constexpr const char* font = "C:/Windows/Fonts/segoeui.ttf"; FileExists(font)) {
    // rlImGui has already added its own font, which stays the default otherwise.
    ImGui::GetIO().FontDefault = ImGui::GetIO().Fonts->AddFontFromFileTTF(font, 18.0f);
  }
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
    session_.store();    // in case we go without warning
  }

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
  const float height =
      ImGui::GetContentRegionAvail().y - lines * ImGui::GetTextLineHeightWithSpacing() - 4;
  ImGui::BeginGroup();
  const float presetHeight = 0.48f * (height - ImGui::GetStyle().ItemSpacing.y);
  presetPanel_.draw(sidebarWidth, presetHeight);
  drawLibrary(height - ImGui::GetStyle().ItemSpacing.y - presetHeight);
  ImGui::EndGroup();
  ImGui::SameLine();
  drawBoard(height);
  drawProblems();
  drawStatus();
  ImGui::End();

  rlImGuiEnd();
  EndDrawing();

  if (const auto change = std::exchange(change_, nullptr)) change(engine_.chain());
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
  ImGui::PushStyleColor(ImGuiCol_Button, muted ? ImVec4{0.55f, 0.22f, 0.25f, 1.0f}
                                               : ImVec4{0.16f, 0.42f, 0.36f, 1.0f});
  if (ImGui::Button(muted ? "MUTED  (space)" : "LIVE  (space)",
                    {ImGui::GetContentRegionAvail().x, 0})) {
    engine_.setMuted(!muted);
  }
  ImGui::PopStyleColor();

  ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - 70);
  float gainDb = engine_.gainDb();
  if (ImGui::SliderFloat("volume", &gainDb, -40.0f, 40.0f, "%.1f dB",
                         ImGuiSliderFlags_AlwaysClamp)) {
    engine_.setGainDb(gainDb);
  }
  if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) engine_.setGainDb(0.0f);
  ImGui::EndGroup();
}

void PedalboardWindow::drawLibrary(float height) {
  ImGui::BeginChild("library", {sidebarWidth, height}, ImGuiChildFlags_Borders);
  const ImGuiPayload* dragged = ImGui::GetDragDropPayload();
  if (dragged && dragged->IsDataType(slotPayload)) {
    ImGui::TextColored(theme::heading, "Drop here to take it off the board");
  } else {
    ImGui::TextColored(theme::heading, "Pedals");
    ImGui::SameLine();
    ImGui::TextDisabled("drag onto the board");
  }
  drawLibraryEntries(library_.builtIn());
  ImGui::SeparatorText("Yours");
  drawLibraryEntries(library_.scripts());
  if (library_.scripts().empty()) {
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextDisabled("Put a .pedal file in the pedals folder and it shows up here.");
    ImGui::PopTextWrapPos();
  }
  ImGui::EndChild();

  if (!ImGui::BeginDragDropTarget()) return;
  if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(slotPayload)) {
    const std::size_t slot = *static_cast<const std::size_t*>(payload->Data);
    change_ = [slot](PedalChain& chain) {
      if (slot < chain.size()) chain.remove(slot);
    };
  }
  ImGui::EndDragDropTarget();
}

void PedalboardWindow::drawLibraryEntries(const std::vector<PedalLibrary::Entry>& entries) {
  for (const PedalLibrary::Entry& entry : entries) {
    ImGui::PushID(entry.type.c_str());
    const ImVec2 corner = ImGui::GetCursorScreenPos();
    ImGui::Selectable("##entry", false, ImGuiSelectableFlags_AllowDoubleClick);
    if (ImGui::IsItemHovered()) {
      ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
      if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
        addPedal(entry.type, engine_.chain().size());
      }
    }
    if (ImGui::BeginDragDropSource()) {
      ImGui::SetDragDropPayload(typePayload, entry.type.data(), entry.type.size());
      ImGui::TextUnformatted(entry.name.c_str());
      ImGui::EndDragDropSource();
    }
    drawGrip(corner, ImGui::GetTextLineHeight());
    ImGui::SameLine(34);
    ImGui::TextUnformatted(entry.name.c_str());
    ImGui::PopID();
  }
}

void PedalboardWindow::addPedal(const std::string& type, std::size_t slot) {
  change_ = [this, type, slot](PedalChain& chain) {
    auto pedal = library_.create(type);
    if (!pedal || slot > chain.size()) return;
    // Whoever puts a pedal on the board wants to hear it.
    pedal->setEnabled(true);
    chain.insert(slot, std::move(pedal));
    scrollTo_ = slot;
  };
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

  panels_.clear();
  if (chain.size() == 0) {
    const char* hint = "Drag a pedal here from the library";
    const ImVec2 space = ImGui::GetContentRegionAvail();
    const ImVec2 size = ImGui::CalcTextSize(hint);
    ImGui::SetCursorPos({0.5f * (space.x - size.x), 0.45f * (space.y - size.y)});
    ImGui::TextDisabled("%s", hint);
  } else {
    const float fitting = (ImGui::GetContentRegionAvail().x - spacing * (count - 1)) / count;
    const float width = std::clamp(fitting, minPedalWidth, maxPedalWidth);
    for (std::size_t slot = 0; slot < chain.size(); slot++) {
      if (slot > 0) ImGui::SameLine();
      const float left = ImGui::GetCursorScreenPos().x;
      panels_.push_back({left, left + width});
      drawPedal(slot, width);
      if (scrollTo_ == slot) {
        ImGui::SetScrollHereX(0.5f);
        scrollTo_.reset();
      }
    }
  }

  // Dragging something to the edge gets to the pedals beyond it.
  if (ImGui::GetDragDropPayload()) {
    const ImVec2 mouse = ImGui::GetMousePos();
    const ImVec2 from = ImGui::GetWindowPos();
    const ImVec2 to{from.x + ImGui::GetWindowWidth(), from.y + ImGui::GetWindowHeight()};
    constexpr float edge = 60.0f;
    const float step = 900.0f * ImGui::GetIO().DeltaTime;
    if (mouse.x >= from.x && mouse.x < to.x && mouse.y >= from.y && mouse.y < to.y) {
      if (mouse.x < from.x + edge) ImGui::SetScrollX(std::max(0.0f, ImGui::GetScrollX() - step));
      if (mouse.x > to.x - edge) {
        ImGui::SetScrollX(std::min(ImGui::GetScrollMaxX(), ImGui::GetScrollX() + step));
      }
    }
  }
  ImGui::EndChild();
  receivePedal();

  // Not part of the panel, which may have scrolled out of sight by now.
  const ImGuiPayload* dragged = ImGui::GetDragDropPayload();
  if (dragged && dragged->IsDataType(slotPayload)) {
    const std::size_t slot = *static_cast<const std::size_t*>(dragged->Data);
    if (slot < chain.size()) ImGui::SetTooltip("%s", chain.at(slot).name().c_str());
  }
}

void PedalboardWindow::receivePedal() {
  const ImVec2 boardMin = ImGui::GetItemRectMin();
  const ImVec2 boardMax = ImGui::GetItemRectMax();
  if (!ImGui::BeginDragDropTarget()) return;

  // The gap closest to the mouse, counting from the one before the first pedal.
  const float mouse = ImGui::GetMousePos().x;
  const auto gap = static_cast<std::size_t>(std::ranges::count_if(
      panels_, [&](const Panel& panel) { return 0.5f * (panel.left + panel.right) < mouse; }));

  constexpr ImGuiDragDropFlags flags =
      ImGuiDragDropFlags_AcceptBeforeDelivery | ImGuiDragDropFlags_AcceptNoDrawDefaultRect;
  bool movesSomething = false;
  if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(typePayload, flags)) {
    movesSomething = true;
    if (payload->IsDelivery()) {
      addPedal(
          {static_cast<const char*>(payload->Data), static_cast<std::size_t>(payload->DataSize)},
          gap);
    }
  } else if (payload = ImGui::AcceptDragDropPayload(slotPayload, flags); payload) {
    const std::size_t from = *static_cast<const std::size_t*>(payload->Data);
    // Taking it out first moves everything after it one slot to the left.
    const std::size_t to = gap > from ? gap - 1 : gap;
    movesSomething = to != from;
    if (payload->IsDelivery()) {
      change_ = [from, to](PedalChain& chain) {
        if (from < chain.size() && to < chain.size()) chain.move(from, to);
      };
    }
  }
  ImGui::EndDragDropTarget();

  if (!movesSomething || panels_.empty()) return;
  const float half = 0.5f * ImGui::GetStyle().ItemSpacing.x;
  const float x =
      std::clamp(gap < panels_.size() ? panels_[gap].left - half : panels_.back().right + half,
                 boardMin.x + 2, boardMax.x - 2);
  ImGui::GetForegroundDrawList()->AddLine({x, boardMin.y}, {x, boardMax.y}, theme::accent, 4.0f);
}

void PedalboardWindow::drawPedal(std::size_t slot, float width) {
  Pedal& pedal = engine_.chain().at(slot);
  bool enabled = pedal.isEnabled();

  ImGui::PushID(&pedal);
  const ImGuiPayload* dragged = ImGui::GetDragDropPayload();
  const bool isDragged = dragged && dragged->IsDataType(slotPayload) &&
                         *static_cast<const std::size_t*>(dragged->Data) == slot;
  if (isDragged) ImGui::PushStyleVar(ImGuiStyleVar_Alpha, 0.35f);
  ImGui::BeginChild("pedal", {width, ImGui::GetContentRegionAvail().y}, ImGuiChildFlags_Borders);

  // Wherever there is no knob or button, the panel is something to drag it by.
  const ImVec2 start = ImGui::GetCursorPos();
  const ImVec2 corner = ImGui::GetCursorScreenPos();
  ImGui::SetNextItemAllowOverlap();
  ImGui::InvisibleButton("grip", ImGui::GetContentRegionAvail());
  if (ImGui::BeginDragDropSource(ImGuiDragDropFlags_SourceNoPreviewTooltip)) {
    ImGui::SetDragDropPayload(slotPayload, &slot, sizeof slot);
    ImGui::EndDragDropSource();
  }
  ImGui::SetCursorPos(start);

  drawGrip(corner, ImGui::GetFrameHeight());
  ImGui::SetCursorPosX(start.x + 20);
  if (ImGui::Checkbox("##on", &enabled)) pedal.setEnabled(enabled);
  ImGui::SetItemTooltip(enabled ? "Switch off" : "Switch on");
  ImGui::SameLine();
  ImGui::AlignTextToFramePadding();
  ImGui::TextUnformatted(pedal.name().c_str());

  const float button = ImGui::GetFrameHeight();
  ImGui::SameLine(ImGui::GetWindowWidth() - button - ImGui::GetStyle().WindowPadding.x);
  ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32_BLACK_TRANS);
  if (ImGui::Button("x", {button, button})) {
    change_ = [slot](PedalChain& chain) { chain.remove(slot); };
  }
  ImGui::SetItemTooltip("Take it off the board");
  ImGui::PopStyleColor();
  ImGui::Separator();

  if (pedal.hasFailed()) {
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextColored(theme::warningText,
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
  if (isDragged) ImGui::PopStyleVar();
  ImGui::PopID();
}

void PedalboardWindow::drawProblems() const {
  for (const script::ScriptFolder::Problem& problem : scripts_.problems()) {
    const std::string place =
        problem.line > 0 ? std::format("{}, line {}", problem.file, problem.line) : problem.file;
    ImGui::TextColored(theme::warningText, "%s: %s", place.c_str(), problem.message.c_str());
  }
}

void PedalboardWindow::drawStatus() {
  const StreamStats stats = audio_.stats();
  if (!audio_.isActive()) {
    ImGui::TextColored(theme::warningText,
                       "The audio stream has stopped. Was the device unplugged?");
    return;
  }
  // Warnings first: the rest may not fit in a narrow window.
  if (const unsigned dropouts = stats.inputDropouts + stats.outputDropouts; dropouts > 0) {
    ImGui::TextColored(theme::warningText, "%u dropouts", dropouts);
    ImGui::SameLine();
  }
  if (limiterDb_ < -0.5f) {
    ImGui::TextColored(theme::warningText, "limiting %.0f dB", limiterDb_);
    ImGui::SameLine();
  }
  // Dropouts are not far away from here.
  if (stats.load > 0.75) {
    ImGui::TextColored(theme::warningText, "these pedals keep the computer %.0f%% busy",
                       100.0 * stats.load);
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
