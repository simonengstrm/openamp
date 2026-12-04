#pragma once
#include <vector>

#include "engine/engine.h"
#include "imgui.h"
#include "tuner/tuner.h"

namespace amp {

// Takes the place of the board while tuning: which tuning it should be, how far off
// the string is, and which strings are left to do.
class TunerPanel {
 public:
  TunerPanel(const Engine& engine, double sampleRate, const Tuning& tuning);

  const Tuning& tuning() const { return tuner_.tuning(); }

  // Listens, and draws what it hears. Returns whether another tuning was picked.
  bool draw(float height, double now, float elapsed);

 private:
  void listen(double now, float elapsed);
  bool drawTunings();
  void drawDial(ImVec2 corner, ImVec2 size) const;
  void drawStrings(ImVec2 corner, ImVec2 size, double now);

  const Engine& engine_;
  Tuner tuner_;
  std::vector<float> samples_;
  double nextListen_ = 0.0;
  // What the dial shows. It follows the reading, but a pointer has some weight.
  float shownCents_ = 0.0f;
  float brightness_ = 0.0f;
};

}  // namespace amp
