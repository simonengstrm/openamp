#include "pitch_detector.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <numbers>

namespace amp {

namespace {

constexpr double pi = std::numbers::pi;

constexpr double minFrequency = 27.0;
constexpr double maxFrequency = 1200.0;
constexpr double windowSeconds = 0.12;
constexpr double lowPassHz = 1500.0;
constexpr double reducedRate = 11000.0;  // at least

// Below this there is only noise and hum. About -66 dB.
constexpr double minLevel = 0.0005;
// How much one period has to look like the next. Two strings at once don't reach it.
constexpr float minSimilarity = 0.9f;

// A bell, zero at both ends.
std::vector<float> bell(std::size_t size) {
  std::vector<float> window(size);
  for (std::size_t i = 0; i < size; i++) {
    const double turn = (static_cast<double>(i) + 0.5) / static_cast<double>(size);
    window[i] = static_cast<float>(0.5 - 0.5 * std::cos(2.0 * pi * turn));
  }
  return window;
}

}  // namespace

PitchDetector::PitchDetector(double sampleRate)
    : step_(std::max<std::size_t>(1, static_cast<std::size_t>(sampleRate / reducedRate))),
      rate_(sampleRate / static_cast<double>(step_)),
      // An average over this length lets through hardly anything above the frequency.
      lowPass_(bell(static_cast<std::size_t>(2.0 * sampleRate / lowPassHz))),
      window_(bell(static_cast<std::size_t>(windowSeconds * rate_))),
      similarity_(static_cast<std::size_t>(rate_ / minFrequency) + 2),
      samples_(window_.size() + similarity_.size()) {
  inputSize_ = (samples_.size() - 1) * step_ + lowPass_.size();
  float sum = 0.0f;
  for (const float weight : lowPass_) sum += weight;
  for (float& weight : lowPass_) weight /= sum;
}

std::optional<double> PitchDetector::detect(std::span<const float> input) {
  if (input.size() < inputSize_) return std::nullopt;
  reduce(input.last(inputSize_));

  double energy = 0.0;
  for (const float x : samples_) energy += static_cast<double>(x) * x;
  if (energy < minLevel * minLevel * static_cast<double>(samples_.size())) return std::nullopt;

  const auto period = findPeriod();
  if (!period) return std::nullopt;
  return refine(rate_ / *period);
}

// The pitch is in the low frequencies, and without the others fewer samples will do.
void PitchDetector::reduce(std::span<const float> input) {
  float sum = 0.0f;
  for (std::size_t i = 0; i < samples_.size(); i++) {
    float smooth = 0.0f;
    for (std::size_t j = 0; j < lowPass_.size(); j++) smooth += lowPass_[j] * input[i * step_ + j];
    samples_[i] = smooth;
    sum += smooth;
  }
  // Some interfaces add a constant, which would look the same at any distance.
  const float average = sum / static_cast<float>(samples_.size());
  for (float& x : samples_) x -= average;
}

// Compares the sound with itself a little later. It looks the same again after one
// period, which also works if the string's lowest partial is weak or missing.
// (The McLeod pitch method.)
std::optional<double> PitchDetector::findPeriod() {
  for (std::size_t lag = 0; lag < similarity_.size(); lag++) {
    float product = 0.0f;
    float energy = 0.0f;
    for (std::size_t i = 0; i < window_.size(); i++) {
      const float a = samples_[i];
      const float b = samples_[i + lag];
      product += window_[i] * a * b;
      energy += window_[i] * (a * a + b * b);
    }
    similarity_[lag] = energy > 0.0f ? 2.0f * product / energy : 0.0f;
  }

  // Everything looks like itself right away, so start after the first dip.
  std::size_t start = 0;
  while (start < similarity_.size() && similarity_[start] > 0.0f) start++;
  if (start == 0 || start == similarity_.size()) return std::nullopt;
  const float best = *std::max_element(similarity_.begin() + static_cast<std::ptrdiff_t>(start),
                                       similarity_.end());
  if (best < minSimilarity) return std::nullopt;

  // Two periods later it looks the same as well, so take the first peak that is about as
  // high as the highest.
  for (std::size_t lag = start; lag + 1 < similarity_.size(); lag++) {
    const float before = similarity_[lag - 1];
    const float here = similarity_[lag];
    const float after = similarity_[lag + 1];
    if (here < 0.95f * best || here < before || here < after) continue;
    // The top is somewhere between the samples.
    const float bend = before - 2.0f * here + after;
    const float offset = bend < 0.0f ? 0.5f * (before - after) / bend : 0.0f;
    const double period = static_cast<double>(lag) + offset;
    if (period < rate_ / maxFrequency) return std::nullopt;
    return period;
  }
  return std::nullopt;
}

// Strings are stiff, so their higher partials are sharp, by several cents on a thick
// one. The pitch to tune to is in the lowest ones. How far each of them turns between
// two moments tells its exact frequency.
double PitchDetector::refine(double frequency) const {
  constexpr int partials = 3;
  const std::size_t hop = samples_.size() - window_.size();
  double sum = 0.0;
  double weights = 0.0;
  for (int partial = 1; partial <= partials; partial++) {
    const double turn = 2.0 * pi * frequency * partial / rate_;  // per sample
    const std::complex<double> rotation = std::polar(1.0, -turn);
    std::complex<double> phase = 1.0;
    std::complex<double> first;
    std::complex<double> second;
    for (std::size_t i = 0; i < window_.size(); i++) {
      first += phase * static_cast<double>(window_[i] * samples_[i]);
      second += phase * static_cast<double>(window_[i] * samples_[i + hop]);
      phase *= rotation;
    }
    second *= std::polar(1.0, -turn * static_cast<double>(hop));
    const double error = std::arg(second * std::conj(first)) / static_cast<double>(hop);
    const double weight = std::norm(first);
    sum += weight * (turn + error) / partial;
    weights += weight;
  }
  if (weights <= 0.0) return frequency;
  const double refined = sum / weights * rate_ / (2.0 * pi);
  // Further off than that, it was something else.
  return std::abs(refined / frequency - 1.0) < 0.02 ? refined : frequency;
}

}  // namespace amp
