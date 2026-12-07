#include "level_panel.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <string>

#include "theme.h"

namespace amp {

namespace {

// The meter's range. Below this a guitar is far too quiet anyway.
constexpr float lowestDb = -60.0f;
// What it listens to each time: long enough to catch the peak of a low E.
constexpr double windowSeconds = 0.1;

using Step = LevelCheck::Step;
using Verdict = LevelCheck::Verdict;

ImU32 colorOf(float db) {
  if (db > LevelCheck::tooHotDb) return theme::bad;
  if (db > LevelCheck::highestGoodDb) return theme::accent;
  return db >= LevelCheck::lowestGoodDb ? theme::good : theme::dimText;
}

void drawBar(ImVec2 corner, float width, float amount, ImU32 color) {
  ImDrawList* draw = ImGui::GetWindowDrawList();
  draw->AddRectFilled(corner, {corner.x + width, corner.y + 6.0f},
                      ImGui::GetColorU32(theme::raised), 3.0f);
  if (amount > 0.0f) {
    draw->AddRectFilled(corner, {corner.x + amount * width, corner.y + 6.0f},
                        ImGui::GetColorU32(color), 3.0f);
  }
}

// Breaks the text into lines where it has to. Returns how many there are.
float drawWrapped(ImVec2 at, const std::string& text, const theme::TextStyle& style, float width) {
  ImFont* font = style.font ? style.font : ImGui::GetFont();
  const char* end = text.data() + text.size();
  ImGui::GetWindowDrawList()->AddText(font, style.size, at, ImGui::GetColorU32(style.color),
                                      text.data(), end, width);
  // ImGui makes every line as high as the font is large.
  const float height = font->CalcTextSizeA(style.size, 1e6f, width, text.data(), end).y;
  return std::max(1.0f, std::round(height / style.size));
}

// Whole numbers read better here, and the knob isn't that precise anyway.
// Adding 0 turns -0, which is what rounding a little below 0 gives, into 0.
std::string decibels(float db) { return std::format("{:.0f} dB", std::round(db) + 0.0f); }

}  // namespace

LevelPanel::LevelPanel(const Engine& engine, double sampleRate)
    : engine_(engine),
      samples_(
          std::min(static_cast<std::size_t>(windowSeconds * sampleRate), RecentSamples::maxCopy)) {}

void LevelPanel::draw(float height, double now) {
  engine_.recentInput().copyLatest(samples_);
  check_.listen(samples_, now);

  ImGui::BeginChild("level", {0, height}, ImGuiChildFlags_Borders);
  const ImVec2 corner = ImGui::GetCursorScreenPos();
  const ImVec2 size = ImGui::GetContentRegionAvail();
  const float width = std::min(size.x - 40.0f, 860.0f);
  const float left = corner.x + 0.5f * (size.x - width);
  const float top = corner.y + std::max(10.0f, 0.12f * (size.y - 420.0f));

  theme::drawText({left, top}, "Setting the input level",
                  {.font = theme::fonts().display, .size = 28.0f});
  const float lines = drawWrapped(
      {left, top + 36.0f},
      "With the gain knob of your audio interface. The Volume at the top of this window comes "
      "after it, and only changes what you hear.",
      {.size = 17.0f, .color = theme::dimText}, width);
  const float meterY = top + 62.0f + 22.0f * lines;
  drawMeter({left, meterY}, width);
  drawSteps({left, meterY + 106.0f}, width, now);
  ImGui::EndChild();
}

void LevelPanel::drawMeter(ImVec2 corner, float width) const {
  constexpr float height = 34.0f;
  constexpr float pitch = 9.0f;
  const auto count = static_cast<int>(width / pitch);
  const float dbPerLight = -lowestDb / static_cast<float>(count);
  const auto xOf = [&](float db) {
    return corner.x + std::clamp((db - lowestDb) / -lowestDb, 0.0f, 1.0f) * width;
  };
  ImDrawList* draw = ImGui::GetWindowDrawList();

  // The lights, with the place to aim for brighter.
  for (int i = 0; i < count; i++) {
    const float db = lowestDb + (static_cast<float>(i) + 0.5f) * dbPerLight;
    const bool isLit = db <= check_.latestDb();
    const bool isSweet = db >= LevelCheck::lowestGoodDb && db <= LevelCheck::highestGoodDb;
    const ImU32 color = colorOf(db) == theme::dimText ? theme::good : colorOf(db);
    const float x = corner.x + static_cast<float>(i) * pitch;
    draw->AddRectFilled({x, corner.y}, {x + pitch - 2.0f, corner.y + height},
                        isLit ? color : theme::mix(theme::raised, color, isSweet ? 0.34f : 0.06f),
                        2.0f);
  }

  // A scale below, and the goal above.
  for (float db = lowestDb; db <= 0.0f; db += 6.0f) {
    theme::drawText({xOf(db), corner.y + height + 6.0f}, std::format("{:.0f}", db),
                    {.size = 14.0f, .color = theme::dimText}, theme::Align::center);
  }
  const float sweetFrom = xOf(LevelCheck::lowestGoodDb);
  const float sweetTo = xOf(LevelCheck::highestGoodDb);
  draw->AddLine({sweetFrom, corner.y - 6.0f}, {sweetTo, corner.y - 6.0f},
                ImGui::GetColorU32(theme::good), 2.0f);
  theme::drawText({0.5f * (sweetFrom + sweetTo), corner.y - 28.0f}, "hardest strumming",
                  {.size = 14.0f, .color = theme::good}, theme::Align::center);

  // What it has found so far.
  const auto mark = [&](float db, const char* label, ImU32 color) {
    if (db < lowestDb) return;
    const float x = xOf(db);
    draw->AddLine({x, corner.y - 3.0f}, {x, corner.y + height + 3.0f}, ImGui::GetColorU32(color),
                  3.0f);
    theme::drawText({x, corner.y + height + 26.0f}, std::format("{} {}", label, decibels(db)),
                    {.size = 15.0f, .color = color}, theme::Align::center);
  };
  mark(check_.noiseDb(), "noise", theme::dimText);
  mark(check_.loudestDb(), "loudest", colorOf(check_.loudestDb()));
}

void LevelPanel::drawSteps(ImVec2 corner, float width, double now) {
  const theme::TextStyle title{.font = theme::fonts().display, .size = 26.0f};
  const theme::TextStyle body{.size = 18.0f};
  const theme::TextStyle dim{.size = 18.0f, .color = theme::dimText};
  constexpr float line = 26.0f;
  float y = corner.y;
  // Titles on one line, and the rest wrapped to as many as it takes.
  const auto say = [&](const std::string& text, const theme::TextStyle& style) {
    if (style.size > 20.0f) {
      theme::drawText({corner.x, y}, text, style, theme::Align::left, width);
      y += 38.0f;
      return;
    }
    y += drawWrapped({corner.x, y}, text, style, width) * line;
  };

  switch (check_.step()) {
    case Step::quiet:
      say("1   Don't play", title);
      say("Turn the volume on the guitar all the way up and choose the pickup you play most. "
          "Rest a hand on the strings so that none rings.",
          body);
      say(check_.wasDisturbed() ? "That was a note. Starting over: keep the strings still."
                                : "Listening for hum and hiss between notes.",
          check_.wasDisturbed() ? theme::TextStyle{.size = 18.0f, .color = theme::accent} : dim);
      drawBar({corner.x, y + 8.0f}, width, check_.progress(now), theme::dimText);
      break;

    case Step::play:
      say("2   Strum hard", title);
      say("As hard as you ever play, for a few seconds: open chords, power chords, low notes.",
          body);
      say(check_.progress(now) > 0.0f ? "Keep going." : "Waiting for the first strum.", dim);
      drawBar({corner.x, y + 8.0f}, width, check_.progress(now), theme::accent);
      break;

    case Step::done: {
      const float change = std::abs(check_.changeDb());
      const Verdict verdict = check_.verdict();
      const std::string loudest = std::format(
          "Your hardest strumming peaked at {}. It should be between {:.0f} and {:.0f} dB.",
          decibels(check_.loudestDb()), LevelCheck::lowestGoodDb, LevelCheck::highestGoodDb);
      switch (verdict) {
        case Verdict::good:
          say("Just right. Leave the knob where it is.",
              {.font = title.font, .size = title.size, .color = theme::good});
          say(loudest, body);
          break;
        case Verdict::tooQuiet:
          say(std::format("Turn the gain up, by about {:.0f} dB", change),
              {.font = title.font, .size = title.size, .color = theme::accent});
          say(loudest, body);
          say("Turn a little, then check again. Too little gain makes the amp sound clean and "
              "notes die early.",
              dim);
          break;
        case Verdict::tooHot:
          say(check_.loudestDb() > LevelCheck::tooHotDb
                  ? std::format("Turn the gain down, by {:.0f} dB or more", change)
                  : std::format("Turn the gain down, by about {:.0f} dB", change),
              {.font = title.font, .size = title.size, .color = theme::bad});
          say(loudest, body);
          say("Peaks that reach the top are cut off, which sounds harsh. On a Focusrite Scarlett, "
              "the ring around the knob must never light up red.",
              dim);
          break;
        case Verdict::nothing:
          say("Nothing came in", {.font = title.font, .size = title.size, .color = theme::bad});
          say("Is the cable in the input that the app listens to, and the guitar's volume up? "
              "On a Scarlett, press INST for a guitar.",
              body);
          break;
      }
      // Only an interface that sends nothing at all is this quiet.
      if (verdict != Verdict::nothing && check_.noiseDb() > -100.0f) {
        y += 6.0f;
        say(std::format("Between notes: {}. A Gate with its threshold at {} keeps that out{}.",
                        decibels(check_.noiseDb()), decibels(check_.gateDb()),
                        verdict == Verdict::good ? "" : " once the gain is right"),
            dim);
        if (check_.gateDb() > -45.0f) {
          say("That is a lot of hum. Sitting further from the computer screen helps, and so does "
              "the humbucker.",
              dim);
        }
      }
      y += 14.0f;
      ImGui::SetCursorScreenPos({corner.x, y});
      ImGui::PushFont(theme::fonts().bold, 16.0f);
      if (theme::mainButton("Check again", theme::accent, {150.0f, 34.0f})) start(now);
      ImGui::PopFont();
      break;
    }
  }
}

}  // namespace amp
