#pragma once
#include <string>
#include <vector>

#include "pedal.h"

namespace amp {

// What a cabinet and the microphone in front of it make of a single click. That
// says everything about their sound, apart from any distortion of their own.
struct ImpulseResponse {
  double sampleRate = 48000.0;
  std::vector<float> samples = {};
};

// A copy that is ready to play: at another sample rate, without silence at either
// end, not longer than needed, and as loud as any other.
std::vector<float> fit(const ImpulseResponse& response, double sampleRate);

// The speaker. Plays the response to every single sample, added up, which is exact
// and has no delay at all.
class Cabinet : public Pedal {
 public:
  enum { lowCut, highCut, level };
  Cabinet(std::string type, std::string name, ImpulseResponse response);

 protected:
  void onPrepare() override;
  void reset() noexcept override;
  float tick(float x) noexcept override;

 private:
  // Splits a sound in two at a frequency, 12 dB per octave.
  struct Crossover {
    float state1 = 0.0f;
    float state2 = 0.0f;
    float frequency = -1.0f;  // that g was calculated for
    float g = 0.0f;

    struct Parts {
      float low;
      float high;
    };
    Parts process(float x, float newFrequency, double sampleRate) noexcept;
  };

  ImpulseResponse response_;
  std::vector<float> taps_;
  std::vector<float> upcoming_;  // the output to be, as far as it is known; a ring
  std::size_t position_ = 0;
  Crossover lowCut_;
  Crossover highCut_;
};

}  // namespace amp
