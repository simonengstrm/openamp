#pragma once
#include <vector>

#include "engine/engine.h"
#include "imgui.h"
#include "tuner/level_check.h"

namespace amp {

// Takes the place of the board while setting the gain knob of the audio interface:
// what to do, what it hears, and how far to turn.
class LevelPanel {
 public:
  LevelPanel(const Engine& engine, double sampleRate);

  // From the first step.
  void start(double now) { check_.start(now); }

  // Listens, and draws what it hears.
  void draw(float height, double now);

 private:
  void drawMeter(ImVec2 corner, float width) const;
  void drawSteps(ImVec2 corner, float width, double now);

  const Engine& engine_;
  LevelCheck check_;
  std::vector<float> samples_;
};

}  // namespace amp
