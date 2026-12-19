#include "level_bar.h"

#include <algorithm>
#include <cstdio>

#include "engine/decibel.h"
#include "imgui.h"
#include "theme.h"
#include "widgets.h"

namespace amp {

namespace {

constexpr float barHeight = 50.0f;
constexpr float volumeWidth = 190.0f;
constexpr float muteWidth = 130.0f;
constexpr float gap = 18.0f;

constexpr float floorDb = -80.0f;
constexpr float fallDbPerSecond = 30.0f;
constexpr double holdSeconds = 2.0;
// Where hard strumming should peak: well above the noise, safely below clipping.
constexpr float sweetSpotFromDb = -12.0f;
constexpr float sweetSpotToDb = -6.0f;
constexpr float tooHotDb = -1.0f;

ImU32 colorOf(float db) {
  if (db > tooHotDb) return theme::bad;
  return db > sweetSpotToDb ? theme::accent : theme::good;
}

}  // namespace

void LevelBar::update(double now, float elapsed) {
  const Meters meters = engine_.readMeters();
  input_.update(meters.inputPeak, now, elapsed);
  output_.update(meters.outputPeak, now, elapsed);
  limiterDb_ = std::min(gainToDb(meters.limiterGain), limiterDb_ + fallDbPerSecond * elapsed);
}

void LevelBar::draw(float titleWidth) {
  const ImVec2 corner = ImGui::GetCursorScreenPos();
  const float width = ImGui::GetContentRegionAvail().x;
  const theme::Fonts& fonts = theme::fonts();
  theme::drawText({corner.x + 4.0f, corner.y + 2.0f}, "AMP",
                  {.font = fonts.display, .size = 32.0f, .color = theme::accent});
  theme::drawText({corner.x + 5.0f, corner.y + 32.0f}, "PLAYGROUND",
                  {.font = fonts.display, .size = 15.0f, .color = theme::dimText});

  const float metersX = corner.x + titleWidth + ImGui::GetStyle().ItemSpacing.x;
  const float muteX = corner.x + width - muteWidth;
  const float volumeX = muteX - gap - volumeWidth;
  const float meterWidth = volumeX - gap - metersX;
  constexpr float meterHeight = 20.0f;
  ImGui::SetCursorScreenPos({metersX, corner.y + 3.0f});
  input_.draw("IN", meterWidth, meterHeight);
  ImGui::SetCursorScreenPos({metersX, corner.y + barHeight - meterHeight - 3.0f});
  output_.draw("OUT", meterWidth, meterHeight);
  ImGui::SetCursorScreenPos({volumeX, corner.y + 3.0f});
  drawVolume(volumeWidth);
  ImGui::SetCursorScreenPos({muteX, corner.y});
  drawMute(muteWidth, barHeight);

  ImGui::SetCursorScreenPos(corner);
  ImGui::Dummy({width, barHeight});
}

void LevelBar::Meter::update(float peak, double now, float elapsed) {
  const float db = gainToDb(peak);
  barDb = std::max(db, barDb - fallDbPerSecond * elapsed);
  if (db >= heldDb || now - heldSince > holdSeconds) {
    heldDb = db >= heldDb ? db : barDb;
    heldSince = now;
  }
}

void LevelBar::Meter::draw(const char* label, float width, float height) const {
  constexpr float labelWidth = 40.0f;
  constexpr float numberWidth = 62.0f;
  const ImVec2 corner = ImGui::GetCursorScreenPos();
  theme::drawText({corner.x, corner.y + 1.0f}, label,
                  {.font = theme::fonts().display, .size = 17.0f, .color = theme::dimText});

  // A row of lights.
  const float left = corner.x + labelWidth;
  const float space = std::max(60.0f, width - labelWidth - numberWidth);
  constexpr float pitch = 9.0f;
  const auto count = static_cast<int>(space / pitch);
  const float dbPerLight = -floorDb / static_cast<float>(count);
  for (int i = 0; i < count; i++) {
    const float db = floorDb + (static_cast<float>(i) + 0.5f) * dbPerLight;
    const bool isLit = db <= barDb;
    const bool isHeld = heldDb > floorDb && std::abs(db - heldDb) <= 0.5f * dbPerLight;
    const bool isSweet = db >= sweetSpotFromDb && db <= sweetSpotToDb;
    const ImU32 dark = theme::mix(theme::raised, colorOf(db), isSweet ? 0.34f : 0.06f);
    const float x = left + static_cast<float>(i) * pitch;
    ImGui::GetWindowDrawList()->AddRectFilled({x, corner.y + 2.0f},
                                              {x + pitch - 2.0f, corner.y + height - 2.0f},
                                              isLit || isHeld ? colorOf(db) : dark, 2.0f);
  }

  char text[16] = "silent";
  if (heldDb > floorDb) std::snprintf(text, sizeof text, "%.0f dB", heldDb);
  const bool isTooHot = heldDb > tooHotDb;
  theme::drawText({corner.x + width, corner.y + 1.0f}, isTooHot ? "too hot" : text,
                  {.size = 16.0f,
                   .color = isTooHot           ? theme::bad
                            : heldDb > floorDb ? theme::text
                                               : theme::dimText},
                  theme::Align::right);
  ImGui::Dummy({width, height});
  ImGui::SetItemTooltip("Hard strumming should reach the brighter part, %.0f to %.0f dB",
                        sweetSpotFromDb, sweetSpotToDb);
}

void LevelBar::drawVolume(float width) {
  static const KnobSpec spec{.name = "Volume",
                             .min = Engine::minGainDb,
                             .max = Engine::maxGainDb,
                             .initial = 0.0f,
                             .unit = "dB"};
  float gainDb = engine_.gainDb();
  if (widgets::control(widgets::ControlStyle::sliders, spec, gainDb, {width, 44.0f},
                       {theme::text, theme::accent})) {
    engine_.setGainDb(gainDb);
  }
}

void LevelBar::drawMute(float width, float height) {
  const bool isMuted = engine_.isMuted();
  const ImVec2 corner = ImGui::GetCursorScreenPos();
  if (ImGui::InvisibleButton("mute", {width, height})) engine_.setMuted(!isMuted);
  const bool isHovered = ImGui::IsItemHovered();
  if (isHovered) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);

  const ImU32 color = isMuted ? theme::bad : theme::good;
  const ImVec2 end{corner.x + width, corner.y + height};
  ImDrawList* draw = ImGui::GetWindowDrawList();
  draw->AddRectFilled(corner, end, theme::mix(theme::panel, color, isHovered ? 0.30f : 0.20f),
                      10.0f);
  draw->AddRect(corner, end, theme::mix(theme::panel, color, 0.70f), 10.0f, 0, 1.5f);
  widgets::drawLed({corner.x + 22.0f, corner.y + 0.5f * height}, 5.0f, !isMuted, color);
  theme::drawText({corner.x + 40.0f, corner.y + 6.0f}, isMuted ? "MUTED" : "LIVE",
                  {.font = theme::fonts().display, .size = 22.0f, .color = theme::text});
  theme::drawText({corner.x + 40.0f, corner.y + 28.0f}, "space bar",
                  {.size = 14.0f, .color = theme::fade(theme::text, 0.65f)});
}

}  // namespace amp
