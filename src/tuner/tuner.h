#pragma once
#include <deque>
#include <optional>
#include <span>
#include <vector>

#include "pitch_detector.h"
#include "tunings.h"

namespace amp {

// Listens to one string after the other and tells how far each is from where it
// should be.
class Tuner {
 public:
  // Closer than that, hardly anyone hears a difference.
  static constexpr double inTuneCents = 3.0;

  struct Reading {
    Note target;
    std::optional<std::size_t> string;  // nothing if any note will do
    double frequency = 0.0;
    double cents = 0.0;       // above the target; 100 is a semitone
    bool isSounding = false;  // if not, this is the last that was heard
    bool isInTune() const { return cents >= -inTuneCents && cents <= inTuneCents; }
  };

  // The tuning has to be one of tunings().
  Tuner(double sampleRate, const Tuning& tuning);

  // Starts over.
  void setTuning(const Tuning& tuning);
  const Tuning& tuning() const { return *tuning_; }

  // The string to tune, or nothing for whichever is the closest. Telling helps if it
  // is so far off that it is closer to another.
  void choose(std::optional<std::size_t> string);
  std::optional<std::size_t> chosen() const { return chosen_; }

  std::size_t inputSize() const { return detector_.inputSize(); }
  // The latest inputSize() samples, some 30 times per second.
  void listen(std::span<const float> samples, double now);

  // Nothing if it has been quiet for a while.
  const std::optional<Reading>& reading() const { return reading_; }
  // Whether the string was in tune when it was last played.
  bool isDone(std::size_t string) const { return isDone_[string]; }
  bool isAllDone() const;

 private:
  void forget();
  std::optional<Reading> read(double frequency) const;
  void judge(const Reading& reading, double now);

  PitchDetector detector_;
  const Tuning* tuning_;
  std::optional<std::size_t> chosen_;
  std::deque<double> recent_;  // frequencies
  std::optional<Reading> reading_;
  double lastHeard_ = 0.0;
  std::vector<bool> isDone_;
  // Whether the current string is in tune, and since when that hasn't changed.
  std::optional<bool> judgement_;
  double judgedSince_ = 0.0;
};

}  // namespace amp
