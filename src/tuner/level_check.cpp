#include "level_check.h"

#include <algorithm>
#include <cmath>

#include "engine/decibel.h"

namespace amp {

void LevelCheck::start(double now) { *this = LevelCheck(now); }

void LevelCheck::listen(std::span<const float> latest, double now) {
  float peak = 0.0f;
  for (const float x : latest) peak = std::max(peak, std::abs(x));
  latestDb_ = std::max(gainToDb(peak), -120.0f);

  switch (step_) {
    case Step::quiet:
      if (latestDb_ > disturbedDb) {
        // Somebody played, or let a string ring. That isn't the noise.
        wasDisturbed_ = true;
        noiseDb_ = -120.0f;
        stepStart_ = now;
        return;
      }
      noiseDb_ = std::max(noiseDb_, latestDb_);
      if (now - stepStart_ >= quietSeconds) {
        step_ = Step::play;
        stepStart_ = now;
      }
      return;

    case Step::play:
      if (firstStrum_ < 0.0 && latestDb_ > std::max(playingDb, noiseDb_ + playingAboveNoiseDb)) {
        firstStrum_ = now;
      }
      if (firstStrum_ >= 0.0) loudestDb_ = std::max(loudestDb_, latestDb_);
      if ((firstStrum_ >= 0.0 && now - firstStrum_ >= playSeconds) ||
          (firstStrum_ < 0.0 && now - stepStart_ >= giveUpSeconds)) {
        step_ = Step::done;
      }
      return;

    case Step::done:
      return;
  }
}

float LevelCheck::progress(double now) const {
  switch (step_) {
    case Step::quiet:
      return static_cast<float>(std::clamp((now - stepStart_) / quietSeconds, 0.0, 1.0));
    case Step::play:
      return firstStrum_ < 0.0
                 ? 0.0f
                 : static_cast<float>(std::clamp((now - firstStrum_) / playSeconds, 0.0, 1.0));
    case Step::done:
      return 1.0f;
  }
  return 0.0f;
}

LevelCheck::Verdict LevelCheck::verdict() const {
  if (firstStrum_ < 0.0) return Verdict::nothing;
  if (loudestDb_ > tooHotDb) return Verdict::tooHot;
  if (loudestDb_ < lowestGoodDb) return Verdict::tooQuiet;
  if (loudestDb_ > highestGoodDb) return Verdict::tooHot;
  return Verdict::good;
}

float LevelCheck::gateDb() const {
  // After the knob is turned, the noise moves along with the guitar. 6 dB above it
  // stays closed through hum that comes and goes.
  const float noiseAfter = noiseDb_ + (verdict() == Verdict::good ? 0.0f : changeDb());
  return std::clamp(std::round(noiseAfter + 6.0f), -80.0f, -20.0f);
}

}  // namespace amp
