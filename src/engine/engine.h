#pragma once
#include <atomic>
#include <cstddef>

#include "decibel.h"
#include "limiter.h"
#include "pedal_chain.h"
#include "pitch_shifter.h"
#include "recent_samples.h"
#include "smoothed_value.h"

namespace amp {

// Extremes since the previous readMeters() call, as linear levels (1.0 = full scale).
struct Meters {
  float inputPeak = 0.0f;
  float outputPeak = 0.0f;
  float limiterGain = 1.0f;  // lowest gain the limiter applied; 1.0 = it did nothing
};

// Turns instrument samples into output samples. Knows nothing about audio
// devices or windows, so tests and offline rendering run exactly the code a
// live guitar does.
//
// process() belongs to the audio thread and never allocates, locks or does I/O.
// The setters and readMeters() may be called from any other thread meanwhile.
class Engine {
 public:
  Engine();

  // Call before the first process(), while no audio is running.
  void prepare(double sampleRate);

  // Mono. `in` and `out` may be the same buffer.
  void process(const float* in, float* out, std::size_t frames) noexcept;

  void setMuted(bool muted) { muted_.store(muted, std::memory_order_relaxed); }
  bool isMuted() const { return muted_.load(std::memory_order_relaxed); }

  PedalChain& chain() { return chain_; }

  // Output volume, after the pedals. It belongs to the app rather than to a board: the
  // speakers and the room don't change with the preset.
  static constexpr float minGainDb = -40.0f;
  static constexpr float maxGainDb = 40.0f;
  void setGainDb(float db) { gainTarget_.store(dbToGain(db), std::memory_order_relaxed); }

  float gainDb() const { return gainToDb(gainTarget_.load(std::memory_order_relaxed)); }

  // Semitones up or down, before the pedals. Like the volume, it belongs to the app.
  void setRetune(int semitones) { retune_.store(semitones, std::memory_order_relaxed); }
  int retune() const { return retune_.load(std::memory_order_relaxed); }

  Meters readMeters();

  // What comes from the instrument, before the pedals and before it is retuned.
  const RecentSamples& recentInput() const { return recentInput_; }

 private:
  // Muted until someone asks for sound: with a microphone and speakers,
  // passing input straight through is a feedback loop.
  std::atomic<bool> muted_{true};
  std::atomic<float> gainTarget_{1.0f};
  std::atomic<int> retune_{0};

  std::atomic<float> inputPeak_{0.0f};
  std::atomic<float> outputPeak_{0.0f};
  std::atomic<float> limiterGain_{1.0f};

  RecentSamples recentInput_;

  PedalChain chain_;

  // Audio thread only.
  PitchShifter shifter_;
  SmoothedValue gain_{1.0f};
  SmoothedValue muteGain_{0.0f};
  Limiter limiter_;
};

}  // namespace amp
