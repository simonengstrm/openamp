#pragma once
#include <span>

namespace amp {

// Finds out how far up the gain knob of the audio interface should be. First it listens
// to the guitar while nobody plays, for the hum and hiss, then to the hardest
// strumming, and compares the two with where they should be.
class LevelCheck {
 public:
  // Where the hardest strumming should peak, in dB below the most the interface takes:
  // high above the noise, and with room for the odd harder hit.
  static constexpr float lowestGoodDb = -12.0f;
  static constexpr float highestGoodDb = -6.0f;
  static constexpr float targetDb = -9.0f;
  // From here on the peaks are about to be cut off.
  static constexpr float tooHotDb = -1.0f;

  static constexpr double quietSeconds = 3.0;
  static constexpr double playSeconds = 6.0;  // from the first strum
  static constexpr double giveUpSeconds = 30.0;

  enum class Step { quiet, play, done };
  enum class Verdict { good, tooQuiet, tooHot, nothing };

  explicit LevelCheck(double now = 0.0) : stepStart_(now) {}

  // From the beginning.
  void start(double now);

  // The latest input, as often as there is new input. It may overlap what came before:
  // only the peaks count.
  void listen(std::span<const float> latest, double now);

  Step step() const { return step_; }
  // Of the step, from 0 to 1. While waiting for the first strum, 0.
  float progress(double now) const;
  // Whether something too loud for noise came in while it should have been quiet,
  // which starts the quiet step over.
  bool wasDisturbed() const { return wasDisturbed_; }

  // Peaks so far, in dB. Very low for nothing.
  float latestDb() const { return latestDb_; }
  float noiseDb() const { return noiseDb_; }
  float loudestDb() const { return loudestDb_; }

  // Once done.
  Verdict verdict() const;
  // How much more gain the interface should give, in dB. Less than 0 is less.
  float changeDb() const { return targetDb - loudestDb_; }
  // A gate threshold that keeps the noise out once the gain is right, in dB.
  float gateDb() const;

 private:
  // Anything above this, or this much above the noise, is playing.
  static constexpr float playingDb = -55.0f;
  static constexpr float playingAboveNoiseDb = 12.0f;
  // While it should be quiet, more than this is somebody touching the strings.
  static constexpr float disturbedDb = -35.0f;

  Step step_ = Step::quiet;
  double stepStart_ = 0.0;
  double firstStrum_ = -1.0;  // below 0 before it
  bool wasDisturbed_ = false;
  float latestDb_ = -120.0f;
  float noiseDb_ = -120.0f;
  float loudestDb_ = -120.0f;
};

}  // namespace amp
