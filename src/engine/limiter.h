#pragma once
#include <algorithm>
#include <cmath>

namespace amp {

// Last thing before the speakers. Gain drops instantly when a sample would
// exceed the ceiling and recovers slowly, so the output can never get louder
// than the ceiling whatever the effects in front of it do. No lookahead: it
// adds no latency, at the price of some distortion while it is working.
class Limiter {
 public:
  static constexpr float ceiling = 0.89f;  // about -1 dBFS

  void prepare(double sampleRate, double releaseSeconds = 0.1) {
    release_ = static_cast<float>(1.0 - std::exp(-1.0 / (sampleRate * releaseSeconds)));
    gain_ = 1.0f;
  }

  float process(float x) noexcept {
    // A diverging filter produces inf and then NaN. Neither may reach the
    // converter, and NaN would stick in gain_ forever.
    if (!std::isfinite(x)) x = 0.0f;

    const float peak = std::abs(x);
    const float allowed = peak > ceiling ? ceiling / peak : 1.0f;
    gain_ = std::min(allowed, gain_ + (1.0f - gain_) * release_);
    return x * gain_;
  }

  float gain() const noexcept { return gain_; }

 private:
  float gain_ = 1.0f;
  float release_ = 1.0f;
};

}  // namespace amp
