#pragma once
#include "engine/engine.h"

namespace amp {

// The top of the window: how loud it is, how loud it should be, and whether it is
// on at all.
class LevelBar {
 public:
  explicit LevelBar(Engine& engine) : engine_(engine) {}

  // Once per frame, whether it is drawn or not.
  void update(double now, float elapsed);
  // The title takes up as much as the column below it.
  void draw(float titleWidth);

  // How much the limiter holds back. 0 or below.
  float limiterDb() const { return limiterDb_; }

 private:
  // Guitar peaks jump around far too fast to read, so the bar falls back slowly
  // and the highest peak stays up for a moment.
  struct Meter {
    float barDb = -120.0f;
    float heldDb = -120.0f;
    double heldSince = 0.0;

    void update(float peak, double now, float elapsed);
    void draw(const char* label, float width, float height) const;
  };

  void drawVolume(float width);
  void drawMute(float width, float height);

  Engine& engine_;
  Meter input_;
  Meter output_;
  float limiterDb_ = 0.0f;
};

}  // namespace amp
