#pragma once
#include <cmath>
#include <numbers>

namespace amp {

// tanh, the softest way to run out of room. Not its value at each sample, but the
// average over the way there from the sample before: that takes out most of the
// overtones that are too high even for an oversampled signal. (After Parker et al.,
// "Reducing the Aliasing of Nonlinear Waveshaping Using Continuous-Time
// Convolution", 2016.)
class SoftClip {
 public:
  explicit SoftClip(double start = 0.0) : start_(start) { reset(); }

  // Starts from silence, which is `start` for a signal with that offset.
  void reset() noexcept {
    previous_ = start_;
    previousIntegral_ = integral(start_);
  }

  float process(double x) noexcept {
    const double current = integral(x);
    const double step = x - previous_;
    // The average is a division by the step, which takes a step.
    const double y = std::abs(step) > 1e-5 ? (current - previousIntegral_) / step
                                           : std::tanh(0.5 * (x + previous_));
    previous_ = x;
    previousIntegral_ = current;
    return static_cast<float>(y);
  }

 private:
  // log(cosh(x)), written so that nothing overflows.
  static double integral(double x) noexcept {
    const double size = std::abs(x);
    return size - std::numbers::ln2 + (size < 20.0 ? std::log1p(std::exp(-2.0 * size)) : 0.0);
  }

  double start_;
  double previous_;
  double previousIntegral_;
};

}  // namespace amp
