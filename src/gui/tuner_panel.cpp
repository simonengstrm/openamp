#include "tuner_panel.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <numbers>
#include <string>

#include "theme.h"

namespace amp {

namespace {

constexpr double listenSeconds = 1.0 / 30.0;

constexpr float dialCents = 50.0f;   // either way
constexpr float dialAngle = 0.95f;   // of its ends from the middle, in radians
constexpr float closeCents = 15.0f;  // almost there

ImU32 colorOf(float cents) {
  const float distance = std::abs(cents);
  if (distance <= static_cast<float>(Tuner::inTuneCents)) return theme::good;
  return distance <= closeCents ? theme::accent : theme::bad;
}

std::string label(const Tuning& tuning) {
  const std::string notes = tuning.notes();
  return notes.empty() || notes == tuning.name ? tuning.name
                                               : std::format("{}    {}", tuning.name, notes);
}

std::string advice(const Tuner::Reading& reading) {
  if (reading.isInTune()) return "In tune";
  const double distance = std::abs(reading.cents);
  const std::string amount = distance < 100.0 ? std::format("{:.0f} cents", distance)
                                              : std::format("{:.1f} semitones", distance / 100.0);
  return reading.cents < 0.0 ? std::format("{} too low, tighten", amount)
                             : std::format("{} too high, loosen", amount);
}

void drawCheck(ImVec2 center, float size, ImU32 color) {
  ImDrawList* draw = ImGui::GetWindowDrawList();
  draw->PathLineTo({center.x - 0.50f * size, center.y});
  draw->PathLineTo({center.x - 0.12f * size, center.y + 0.38f * size});
  draw->PathLineTo({center.x + 0.52f * size, center.y - 0.38f * size});
  draw->PathStroke(ImGui::GetColorU32(color), 0, 2.2f);
}

}  // namespace

TunerPanel::TunerPanel(const Engine& engine, double sampleRate, const Tuning& tuning)
    : engine_(engine), tuner_(sampleRate, tuning), samples_(tuner_.inputSize()) {}

bool TunerPanel::draw(float height, double now, float elapsed) {
  listen(now, elapsed);

  ImGui::BeginChild("tuner", {0, height}, ImGuiChildFlags_Borders);
  const bool isPicked = drawTunings();

  const ImVec2 corner = ImGui::GetCursorScreenPos();
  const ImVec2 size = ImGui::GetContentRegionAvail();
  const float stringsHeight =
      tuner_.tuning().strings.empty() ? 0.0f : std::clamp(0.30f * size.y, 96.0f, 190.0f);
  drawDial(corner, {size.x, size.y - stringsHeight});
  drawStrings({corner.x, corner.y + size.y - stringsHeight}, {size.x, stringsHeight}, now);
  ImGui::EndChild();
  return isPicked;
}

void TunerPanel::listen(double now, float elapsed) {
  if (now >= nextListen_) {
    nextListen_ = now + listenSeconds;
    engine_.recentInput().copyLatest(samples_);
    tuner_.listen(samples_, now);
  }

  const auto& reading = tuner_.reading();
  const auto follow = [&](float& shown, float target, float seconds) {
    shown += (target - shown) * (1.0f - std::exp(-elapsed / seconds));
  };
  const float target =
      reading ? std::clamp(static_cast<float>(reading->cents), -dialCents, dialCents) : 0.0f;
  // Coming from nothing, it starts at the right place.
  if (brightness_ < 0.05f) shownCents_ = target;
  if (reading) follow(shownCents_, target, 0.07f);
  follow(brightness_, !reading ? 0.0f : reading->isSounding ? 1.0f : 0.4f, 0.10f);
}

bool TunerPanel::drawTunings() {
  const Tuning* picked = nullptr;
  ImGui::SetNextItemWidth(std::min(360.0f, ImGui::GetContentRegionAvail().x));
  if (ImGui::BeginCombo("##tuning", label(tuning()).c_str(), ImGuiComboFlags_HeightLargest)) {
    const std::string* group = nullptr;
    for (const Tuning& tuning : tunings()) {
      if (!group || *group != tuning.group) {
        if (group) ImGui::Dummy({0, 2});
        theme::heading(tuning.group);
        group = &tuning.group;
      }
      if (ImGui::Selectable(std::format("  {}", tuning.name).c_str(), &tuning == &this->tuning())) {
        picked = &tuning;
      }
      ImGui::SameLine(190.0f);
      ImGui::TextDisabled("%s", tuning.notes().c_str());
    }
    ImGui::EndCombo();
  }
  if (!picked || picked == &tuning()) return false;
  tuner_.setTuning(*picked);
  return true;
}

void TunerPanel::drawDial(ImVec2 corner, ImVec2 size) const {
  // As large as fits, with the numbers above and two lines of text below.
  constexpr float above = 34.0f;
  constexpr float below = 12.0f;
  const float radius =
      std::clamp(std::min(size.y - above - below, 0.5f * size.x / 0.95f), 120.0f, 380.0f);
  const ImVec2 center{corner.x + 0.5f * size.x,
                      corner.y + above + radius + 0.5f * (size.y - above - below - radius)};
  const auto at = [&](float cents, float distance) {
    const float angle = cents / dialCents * dialAngle;
    return ImVec2{center.x + distance * std::sin(angle), center.y - distance * std::cos(angle)};
  };
  const auto arc = [&](float from, float to, float distance, float width, ImU32 color) {
    constexpr float top = -0.5f * std::numbers::pi_v<float>;
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->PathArcTo(center, distance, top + from / dialCents * dialAngle,
                    top + to / dialCents * dialAngle);
    draw->PathStroke(ImGui::GetColorU32(color), 0, width);
  };
  ImDrawList* draw = ImGui::GetWindowDrawList();

  const auto& reading = tuner_.reading();
  const bool isInTune = reading && reading->isInTune();
  constexpr auto zone = static_cast<float>(Tuner::inTuneCents);
  arc(-dialCents, dialCents, radius, 2.0f, theme::border);
  if (isInTune) arc(-zone, zone, 0.92f * radius, 0.22f * radius, theme::fade(theme::good, 0.16f));
  arc(-zone, zone, radius, 6.0f,
      theme::mix(theme::raised, theme::good, isInTune ? std::max(0.5f, brightness_) : 0.5f));

  for (int cents = -50; cents <= 50; cents += 5) {
    const auto position = static_cast<float>(cents);
    const bool isLong = cents % 10 == 0;
    draw->AddLine(at(position, 0.97f * radius), at(position, (isLong ? 0.90f : 0.94f) * radius),
                  ImGui::GetColorU32(isLong ? theme::dimText : theme::border), 2.0f);
    if (cents % 20 != 0 && std::abs(cents) != 50) continue;
    const ImVec2 number = at(position, radius + 16.0f);
    theme::drawText({number.x, number.y - 9.0f},
                    cents > 0 ? std::format("+{}", cents) : std::format("{}", cents),
                    {.size = 15.0f, .color = theme::dimText}, theme::Align::center);
  }

  if (brightness_ > 0.02f) {
    const ImU32 color = theme::fade(colorOf(shownCents_), brightness_);
    const ImVec2 tip = at(shownCents_, 0.99f * radius);
    draw->AddLine(at(shownCents_, 0.74f * radius), tip, ImGui::GetColorU32(color), 5.0f);
    draw->AddCircleFilled(at(shownCents_, 0.74f * radius), 2.5f, ImGui::GetColorU32(color));
    draw->AddCircleFilled(tip, 2.5f, ImGui::GetColorU32(color));
  }

  // Inside of it: the note, and what to do.
  const float noteSize = std::clamp(0.38f * radius, 48.0f, 130.0f);
  const float noteY = center.y - 0.66f * radius;
  const float textY = noteY + 1.12f * noteSize;
  if (!reading) {
    const bool isAllDone = tuner_.isAllDone();
    if (isAllDone) {
      drawCheck({center.x, noteY + 0.6f * noteSize}, 0.6f * noteSize, theme::good);
    }
    theme::drawText({center.x, textY}, isAllDone ? "All strings are in tune" : "Play one string",
                    {.font = theme::fonts().display,
                     .size = 24.0f,
                     .color = isAllDone ? theme::good : theme::dimText},
                    theme::Align::center);
    return;
  }
  const ImU32 ink = theme::mix(theme::dimText, theme::text, brightness_);
  const theme::TextStyle noteStyle{.font = theme::fonts().display, .size = noteSize, .color = ink};
  theme::drawText({center.x, noteY}, reading->target.name, noteStyle, theme::Align::center);
  ImFont* font = noteStyle.font ? noteStyle.font : ImGui::GetFont();
  const float noteWidth = font->CalcTextSizeA(noteSize, 1e6f, 0.0f, reading->target.name.c_str()).x;
  theme::drawText(
      {center.x + 0.5f * noteWidth + 4.0f, noteY + 0.66f * noteSize},
      std::format("{}", reading->target.octave),
      {.font = theme::fonts().display, .size = 0.28f * noteSize, .color = theme::dimText});
  theme::drawText({center.x, textY}, advice(*reading),
                  {.font = theme::fonts().display,
                   .size = 24.0f,
                   .color = colorOf(static_cast<float>(reading->cents))},
                  theme::Align::center);
  theme::drawText({center.x, textY + 30.0f},
                  std::format("{:.1f} Hz, should be {:.1f}", reading->frequency,
                              frequencyOf(reading->target.number)),
                  {.size = 16.0f, .color = theme::dimText}, theme::Align::center);
}

void TunerPanel::drawStrings(ImVec2 corner, ImVec2 size, double now) {
  const std::vector<Note>& strings = tuning().strings;
  if (strings.empty()) return;
  constexpr float helpHeight = 24.0f;
  const auto count = static_cast<float>(strings.size());
  const float pitch = std::min(96.0f, size.x / count);
  const float radius = std::min(24.0f, 0.42f * pitch);
  const float left = corner.x + 0.5f * (size.x - count * pitch);
  const float bottom = corner.y + size.y - helpHeight;
  const auto& reading = tuner_.reading();
  ImDrawList* draw = ImGui::GetWindowDrawList();

  for (std::size_t i = 0; i < strings.size(); i++) {
    const ImVec2 center{left + (static_cast<float>(i) + 0.5f) * pitch, corner.y + radius + 4.0f};
    const bool isChosen = tuner_.chosen() == i;
    const bool isPlaying = reading && reading->string == i;

    ImGui::PushID(static_cast<int>(i));
    ImGui::SetCursorScreenPos({center.x - 0.5f * pitch, corner.y});
    if (ImGui::InvisibleButton("string", {pitch, bottom - corner.y})) {
      tuner_.choose(isChosen ? std::nullopt : std::optional(i));
    }
    const bool isHovered = ImGui::IsItemHovered();
    if (isHovered) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    ImGui::PopID();

    const ImU32 color = isPlaying  ? colorOf(static_cast<float>(reading->cents))
                        : isChosen ? theme::accent
                                   : theme::border;

    // The string itself, thicker for lower notes and moving while it sounds.
    const float thickness =
        std::clamp(0.12f * static_cast<float>(70 - strings[i].number), 1.0f, 5.0f);
    const float swing =
        isPlaying && reading->isSounding ? 3.0f * static_cast<float>(std::sin(50.0 * now)) : 0.0f;
    const float top = center.y + radius;
    draw->PathLineTo({center.x, top});
    for (int part = 1; part <= 16; part++) {
      const float along = static_cast<float>(part) / 16.0f;
      draw->PathLineTo({center.x + swing * std::sin(along * std::numbers::pi_v<float>),
                        top + along * (bottom - top)});
    }
    draw->PathStroke(
        ImGui::GetColorU32(isPlaying ? theme::mix(theme::dimText, color, 0.5f)
                                     : theme::mix(theme::border, theme::dimText, 0.4f)),
        0, thickness);

    draw->AddCircleFilled(center, radius,
                          ImGui::GetColorU32(theme::mix(theme::raised, color,
                                                        isPlaying || isChosen ? 0.25f
                                                        : isHovered           ? 0.6f
                                                                              : 0.0f)));
    draw->AddCircle(center, radius, ImGui::GetColorU32(color), 0, isChosen ? 3.0f : 1.5f);
    theme::drawText({center.x, center.y - 12.0f}, strings[i].name,
                    {.font = theme::fonts().display, .size = 22.0f}, theme::Align::center);
    if (tuner_.isDone(i)) {
      const ImVec2 badge{center.x + 0.75f * radius, center.y - 0.75f * radius};
      draw->AddCircleFilled(badge, 9.0f, ImGui::GetColorU32(theme::good));
      drawCheck(badge, 9.0f, theme::background);
    }
  }

  theme::drawText({corner.x + 0.5f * size.x, bottom + 5.0f},
                  tuner_.chosen()
                      ? "Only this string. Click it again to pick the closest one."
                      : "Picks the closest string. Far off? Click the one you are tuning.",
                  {.size = 16.0f, .color = theme::dimText}, theme::Align::center, size.x);
}

}  // namespace amp
