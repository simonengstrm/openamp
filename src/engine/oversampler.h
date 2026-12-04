#pragma once
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>

namespace amp {

// Doubles or halves the sample rate, with a low-pass at the edge of the lower one.
// Two chains of all-pass filters whose sum is that low-pass: steep, cheap and with
// next to no delay. (After Valenzuela and Constantinides, 1983.)
template <std::size_t Coefficients>
class HalfBand {
 public:
  // `transition` is the width of the band between passing and stopping, relative to
  // the higher rate. Narrower needs more coefficients for the same rejection.
  explicit HalfBand(double transition) {
    double k = std::tan((1.0 - 2.0 * transition) * std::numbers::pi / 4.0);
    k *= k;
    const double root = std::pow(1.0 - k * k, 0.25);
    const double e = 0.5 * (1.0 - root) / (1.0 + root);
    const double e4 = e * e * e * e;
    const double q = e * (1.0 + e4 * (2.0 + e4 * (15.0 + 150.0 * e4)));
    const double order = 2.0 * Coefficients + 1.0;

    for (std::size_t i = 0; i < Coefficients; i++) {
      const double angle = static_cast<double>(i + 1) * std::numbers::pi / order;
      double numerator = 0.0;
      double denominator = 0.5;
      for (int n = 0; n < 12; n++) {  // the terms vanish long before that
        const double sign = n % 2 ? -1.0 : 1.0;
        numerator += sign * std::pow(q, n * (n + 1)) * std::sin((2 * n + 1) * angle);
        if (n > 0) denominator += sign * std::pow(q, n * n) * std::cos(2 * n * angle);
      }
      const double w = std::sqrt(std::sqrt(q)) * numerator / denominator;
      const double ww = w * w;
      const double x = std::sqrt((1.0 - ww * k) * (1.0 - ww / k)) / (1.0 + ww);
      coefficients_[i] = static_cast<float>((1.0 - x) / (1.0 + x));
    }
  }

  void reset() noexcept { states_ = {}; }

  void up(float x, float& first, float& second) noexcept {
    first = second = x;
    allPass(first, second);
  }

  float down(float first, float second) noexcept {
    allPass(second, first);
    return 0.5f * (first + second);
  }

 private:
  struct State {
    float x = 0.0f;
    float y = 0.0f;
  };

  void allPass(float& even, float& odd) noexcept {
    for (std::size_t i = 0; i < Coefficients; i++) {
      float& sample = i % 2 ? odd : even;
      State& state = states_[i];
      const float y = (sample - state.y) * coefficients_[i] + state.x;
      state.x = sample;
      state.y = y;
      sample = y;
    }
  }

  std::array<float, Coefficients> coefficients_{};
  std::array<State, Coefficients> states_{};
};

// Runs a distortion at eight times the sample rate. Distorting creates overtones
// without end, and the ones too high for the sample rate don't go away: they come
// back mirrored, as notes that have nothing to do with the one being played. Up here
// they have room, and are filtered out on the way down.
class Oversampler {
 public:
  static constexpr int factor = 8;

  void reset() noexcept {
    up1_.reset();
    up2_.reset();
    up3_.reset();
    down1_.reset();
    down2_.reset();
    down3_.reset();
  }

  // `distort` turns one sample into the next, at the higher rate.
  template <typename Distort>
  float process(float x, Distort&& distort) noexcept {
    float two[2];
    up1_.up(x, two[0], two[1]);
    for (float& a : two) {
      float four[2];
      up2_.up(a, four[0], four[1]);
      for (float& b : four) {
        float eight[2];
        up3_.up(b, eight[0], eight[1]);
        for (float& c : eight) c = distort(c);
        b = down3_.down(eight[0], eight[1]);
      }
      a = down2_.down(four[0], four[1]);
    }
    return down1_.down(two[0], two[1]);
  }

 private:
  // Only the first has to be steep. The others have empty octaves to work with.
  HalfBand<8> up1_{0.04}, down1_{0.04};
  HalfBand<4> up2_{0.25}, down2_{0.25};
  HalfBand<3> up3_{0.35}, down3_{0.35};
};

}  // namespace amp
