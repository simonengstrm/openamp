#pragma once
#include <memory>
#include <vector>

#include "oversampler.h"
#include "pedal.h"
#include "soft_clip.h"

namespace amp {

// Silences the input while nothing is played. Pickups hum all the time, and
// everything after them, distortion above all, makes that louder.
class Gate : public Pedal {
 public:
  enum { threshold, release };
  Gate();

 protected:
  void reset() noexcept override;
  float tick(float x) noexcept override;

 private:
  float envelope_ = 0.0f;
  float gain_ = 0.0f;
  bool open_ = false;
};

// Soft clipping, then a low-pass to take the fizz off.
class Drive : public Pedal {
 public:
  enum { gain, tone, level };
  Drive();

 protected:
  void reset() noexcept override;
  float tick(float x) noexcept override;

 private:
  Oversampler oversampler_;
  SoftClip clip_;
  float lowpass_ = 0.0f;
};

// Resonant low-pass, 12 dB per octave.
class Filter : public Pedal {
 public:
  enum { cutoff, resonance };
  Filter();

 protected:
  void reset() noexcept override;
  float tick(float x) noexcept override;

 private:
  float state1_ = 0.0f;
  float state2_ = 0.0f;
};

// Echo. Turning the time knob bends the pitch of what is in the line, the way
// changing the speed of a tape echo does.
class Delay : public Pedal {
 public:
  enum { time, feedback, mix };
  Delay();

 protected:
  void onPrepare() override;
  void reset() noexcept override;
  float tick(float x) noexcept override;

 private:
  std::vector<float> line_;
  std::size_t writePosition_ = 0;
};

// One of each built-in pedal, in a sensible playing order, switched off.
std::vector<std::shared_ptr<Pedal>> makePedals();

}  // namespace amp
