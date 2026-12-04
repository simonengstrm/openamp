#pragma once
#include <cmath>

namespace amp {

// A control value that glides to its target, so turning a knob or muting never
// puts a step (an audible click) into the signal.
class SmoothedValue {
 public:
  explicit SmoothedValue(float initial) : current_(initial) {}

  void prepare(double sampleRate, double timeConstantSeconds = 0.005) {
    coefficient_ = static_cast<float>(1.0 - std::exp(-1.0 / (sampleRate * timeConstantSeconds)));
  }

  float next(float target) noexcept {
    const float difference = target - current_;
    // Land exactly on the target: an exponential never arrives by itself, and
    // "muted" has to mean zero. The last step is 80 dB down, so inaudible.
    current_ = std::abs(difference) < 1e-4f ? target : current_ + difference * coefficient_;
    return current_;
  }

  // For when nobody is listening.
  void jumpTo(float value) noexcept { current_ = value; }

  float current() const noexcept { return current_; }

 private:
  float current_;
  float coefficient_ = 1.0f;
};

}  // namespace amp
