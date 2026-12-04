#include "cabinet.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <iterator>
#include <numbers>
#include <utility>

#include "decibel.h"

namespace amp {

namespace {

const std::vector<KnobSpec> cabinetKnobs = {
    {"low cut", 20.0f, 500.0f, 20.0f, "Hz", true},
    {"high cut", 1000.0f, 20000.0f, 20000.0f, "Hz", true},
    {"level", -24.0f, 24.0f, 0.0f, "dB"},
};

// 85 ms at 48 kHz. After that a cabinet is silent and the room takes over.
constexpr std::size_t maxTaps = 4096;

// Windowed sinc interpolation. Slow and good; it runs once per cabinet.
std::vector<float> resample(const std::vector<float>& in, double ratio, std::size_t maxSamples) {
  const auto size = static_cast<std::size_t>(std::ceil(static_cast<double>(in.size()) * ratio));
  std::vector<float> out(std::min(maxSamples, size));
  if (ratio == 1.0) {
    std::copy_n(in.begin(), out.size(), out.begin());
    return out;
  }
  const double cutoff = 0.97 * std::min(1.0, ratio);
  const double reach = 48.0 / cutoff;
  for (std::size_t n = 0; n < out.size(); n++) {
    const double center = static_cast<double>(n) / ratio;
    const auto from = static_cast<std::size_t>(std::max(0.0, std::ceil(center - reach)));
    const auto to = std::min(in.size(), static_cast<std::size_t>(center + reach) + 1);
    double sum = 0.0;
    for (std::size_t k = from; k < to; k++) {
      const double distance = static_cast<double>(k) - center;
      const double x = std::numbers::pi * cutoff * distance;
      const double window = 0.5 + 0.5 * std::cos(std::numbers::pi * distance / reach);
      sum += in[k] * window * (std::abs(x) < 1e-9 ? 1.0 : std::sin(x) / x);
    }
    out[n] = static_cast<float>(sum * cutoff);
  }
  return out;
}

// The average over the range that matters for a guitar, every octave counting the
// same.
double loudness(const std::vector<float>& taps, double sampleRate) {
  constexpr int frequencies = 64;
  double power = 0.0;
  for (int i = 0; i < frequencies; i++) {
    const double frequency = 100.0 * std::pow(50.0, i / (frequencies - 1.0));  // to 5 kHz
    const auto step = std::polar(1.0, -2.0 * std::numbers::pi * frequency / sampleRate);
    std::complex<double> phase = 1.0, sum = 0.0;
    for (const float tap : taps) {
      sum += phase * static_cast<double>(tap);
      phase *= step;
    }
    power += std::norm(sum) / frequencies;
  }
  return std::sqrt(power);
}

}  // namespace

std::vector<float> fit(const ImpulseResponse& response, double sampleRate) {
  const std::vector<float>& in = response.samples;
  float peak = 0.0f;
  for (const float x : in) peak = std::max(peak, std::abs(x));
  if (peak == 0.0f) return {};

  // Many recordings start with the time the sound took to the microphone, which
  // would be nothing but latency here. A little is kept for the attack to rise in.
  const auto attack = std::ranges::find_if(in, [&](float x) { return std::abs(x) > 0.02f * peak; });
  const auto margin = static_cast<std::ptrdiff_t>(0.0002 * response.sampleRate);
  const auto begin = attack - std::min(margin, attack - in.begin());
  const auto end = std::find_if(in.rbegin(), std::make_reverse_iterator(attack),
                                [&](float x) { return std::abs(x) > 1e-4f * peak; });
  std::vector<float> taps =
      resample({begin, end.base()}, sampleRate / response.sampleRate, maxTaps);

  // A sudden end would be a click of its own.
  const std::size_t fade = taps.size() / 8;
  for (std::size_t i = 0; i < fade; i++) {
    const double phase = std::numbers::pi * static_cast<double>(i) / static_cast<double>(fade);
    taps[taps.size() - 1 - i] *= static_cast<float>(0.5 - 0.5 * std::cos(phase));
  }

  const double level = loudness(taps, sampleRate);
  for (float& tap : taps) tap = level > 0.0 ? static_cast<float>(tap / level) : 0.0f;
  return taps;
}

Cabinet::Cabinet(std::string type, std::string name, ImpulseResponse response)
    : Pedal(std::move(type), std::move(name), cabinetKnobs), response_(std::move(response)) {}

void Cabinet::onPrepare() {
  taps_ = fit(response_, sampleRate());
  upcoming_.resize(std::max<std::size_t>(1, taps_.size()));
  lowCut_.frequency = highCut_.frequency = -1.0f;
}

void Cabinet::reset() noexcept {
  std::ranges::fill(upcoming_, 0.0f);
  position_ = 0;
  lowCut_.state1 = lowCut_.state2 = highCut_.state1 = highCut_.state2 = 0.0f;
}

float Cabinet::tick(float x) noexcept {
  // In two plain loops, up to the end of the ring and from its start, because the
  // compiler can turn those into several additions at once.
  const std::size_t toEnd = std::min(taps_.size(), upcoming_.size() - position_);
  const std::size_t fromStart = taps_.size() - toEnd;
  const float* taps = taps_.data();
  float* ring = upcoming_.data() + position_;
  for (std::size_t i = 0; i < toEnd; i++) ring[i] += x * taps[i];
  taps += toEnd;
  ring = upcoming_.data();
  for (std::size_t i = 0; i < fromStart; i++) ring[i] += x * taps[i];

  float y = std::exchange(upcoming_[position_], 0.0f);
  position_ = position_ + 1 == upcoming_.size() ? 0 : position_ + 1;

  y = lowCut_.process(y, value(lowCut), sampleRate()).high;
  y = highCut_.process(y, value(highCut), sampleRate()).low;
  return y * dbToGain(value(level));
}

// The same filter as the Filter pedal, see there.
Cabinet::Crossover::Parts Cabinet::Crossover::process(float x, float newFrequency,
                                                      double sampleRate) noexcept {
  if (newFrequency != frequency) {
    frequency = newFrequency;
    const double limited = std::min<double>(frequency, 0.45 * sampleRate);
    g = static_cast<float>(std::tan(std::numbers::pi * limited / sampleRate));
  }
  constexpr float damping = std::numbers::sqrt2_v<float>;
  const float band = (state1 + g * (x - state2)) / (1.0f + g * (g + damping));
  const float low = state2 + g * band;
  state1 = 2.0f * band - state1;
  state2 = 2.0f * low - state2;
  return {.low = low, .high = x - damping * band - low};
}

}  // namespace amp
