#pragma once
#include "oversampler.h"
#include "pedal.h"
#include "soft_clip.h"

namespace amp {

// A tube amplifier: three preamp stages, the tone controls of a British amp, and a
// power amp that gives in when pushed. What comes out sounds harsh without a
// cabinet after it, as it would from a real one.
class Amp : public Pedal {
 public:
  enum { gain, bass, mid, treble, presence, master, level };
  Amp();

 protected:
  void onPrepare() override;
  void reset() noexcept override;
  float tick(float x) noexcept override;

 private:
  // The simplest filter there is. What it lets through is the low part; the rest
  // is the high one.
  struct OnePole {
    float coefficient = 0.0f;
    float state = 0.0f;

    void prepare(double frequency, double sampleRate);
    float low(float x) noexcept { return state += (x - state) * coefficient; }
    float high(float x) noexcept { return x - low(x); }
  };

  // Clips one side of the wave earlier than the other. That makes even overtones,
  // which are what people call warm.
  class Tube {
   public:
    float process(float x) noexcept { return clip_.process(x + bias) - offset_; }
    void reset() noexcept { clip_.reset(); }

   private:
    static constexpr float bias = 0.35f;
    float offset_ = std::tanh(bias);
    SoftClip clip_{bias};
  };

  // One circuit for three knobs, which is why they influence each other.
  struct ToneStack {
    double b[4]{}, a[4]{};  // a[0] is 1
    double state[3]{};
    float bass = -1.0f, mid = -1.0f, treble = -1.0f;  // that the rest was made for

    void set(float newBass, float newMid, float newTreble, double sampleRate) noexcept;
    float process(float x) noexcept;
  };

  float amplify(float x) noexcept;

  Oversampler oversampler_;
  Tube tubes_[3];
  SoftClip powerAmp_;
  OnePole tightness_, couplings_[3], rolloffs_[2], presence_;
  ToneStack tone_;
  float sag_ = 0.0f;
  float sagRise_ = 0.0f;
  float sagFall_ = 0.0f;

  // For amplify(); the same for all it does to one sample of the input.
  float stageGain_ = 1.0f;
  float makeupGain_ = 1.0f;
  float masterGain_ = 1.0f;
  float presenceGain_ = 0.0f;
};

}  // namespace amp
