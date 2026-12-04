#include "pedals.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "decibel.h"

namespace amp {

namespace {

const std::vector<KnobSpec> gateKnobs = {
    {"threshold", -80.0f, -20.0f, -55.0f, "dB"},
    {"release", 10.0f, 500.0f, 100.0f, "ms", true},
};

const std::vector<KnobSpec> driveKnobs = {
    {"gain", 0.0f, 50.0f, 25.0f, "dB"},
    {"tone", 500.0f, 10000.0f, 3500.0f, "Hz", true},
    {"level", -40.0f, 0.0f, -15.0f, "dB"},
};

const std::vector<KnobSpec> filterKnobs = {
    {"cutoff", 80.0f, 12000.0f, 2000.0f, "Hz", true},
    {"resonance", 0.5f, 10.0f, 0.7f, "", true},
};

constexpr float maxDelayMs = 1000.0f;
const std::vector<KnobSpec> delayKnobs = {
    {"time", 20.0f, maxDelayMs, 350.0f, "ms", true, 0.15},
    {"feedback", 0.0f, 0.95f, 0.4f},
    {"mix", 0.0f, 1.0f, 0.3f},
};

// How far a one-pole filter moves towards its input per sample.
float onePole(double timeConstantSeconds, double sampleRate) {
  return static_cast<float>(1.0 - std::exp(-1.0 / (timeConstantSeconds * sampleRate)));
}

}  // namespace

// ---------------------------------------------------------------------------
Gate::Gate() : Pedal("builtin:Gate", "Gate", gateKnobs) {}

void Gate::reset() noexcept {
  envelope_ = 0.0f;
  gain_ = 0.0f;
  open_ = false;
}

float Gate::tick(float x) noexcept {
  // Rises at once and falls slowly enough to bridge the cycles of a low E.
  const float level = std::abs(x);
  envelope_ = level > envelope_ ? level : envelope_ + (level - envelope_) * onePole(0.02, sampleRate());

  // Closing 6 dB below where it opens keeps a fading note from chattering.
  const float opensAt = dbToGain(value(threshold));
  if (envelope_ > opensAt) open_ = true;
  if (envelope_ < 0.5f * opensAt) open_ = false;

  const double seconds = open_ ? 0.0005 : 0.001 * value(release);
  gain_ += ((open_ ? 1.0f : 0.0f) - gain_) * onePole(seconds, sampleRate());
  return x * gain_;
}

// ---------------------------------------------------------------------------
Drive::Drive() : Pedal("builtin:Drive", "Drive", driveKnobs) {}

void Drive::reset() noexcept {
  oversampler_.reset();
  clip_.reset();
  lowpass_ = 0.0f;
}

float Drive::tick(float x) noexcept {
  const float clipped = oversampler_.process(
      x * dbToGain(value(gain)), [this](float y) { return clip_.process(y); });
  const double timeConstant = 1.0 / (2.0 * std::numbers::pi * value(tone));
  lowpass_ += (clipped - lowpass_) * onePole(timeConstant, sampleRate());
  return lowpass_ * dbToGain(value(level));
}

// ---------------------------------------------------------------------------
Filter::Filter() : Pedal("builtin:Filter", "Filter", filterKnobs) {}

void Filter::reset() noexcept { state1_ = state2_ = 0.0f; }

// State variable filter after Zavalishin: unlike a biquad it stays well behaved
// while its knobs are being turned.
float Filter::tick(float x) noexcept {
  const double frequency = std::min<double>(value(cutoff), 0.45 * sampleRate());
  const auto g = static_cast<float>(std::tan(std::numbers::pi * frequency / sampleRate()));
  const float damping = 1.0f / value(resonance);

  const float band = (state1_ + g * (x - state2_)) / (1.0f + g * (g + damping));
  const float low = state2_ + g * band;
  state1_ = 2.0f * band - state1_;
  state2_ = 2.0f * low - state2_;
  return low;
}

// ---------------------------------------------------------------------------
Delay::Delay() : Pedal("builtin:Delay", "Delay", delayKnobs) {}

void Delay::onPrepare() {
  // Two spare samples for the interpolation.
  line_.resize(static_cast<std::size_t>(std::ceil(0.001 * maxDelayMs * sampleRate())) + 2);
}

void Delay::reset() noexcept {
  std::ranges::fill(line_, 0.0f);
  writePosition_ = 0;
}

float Delay::tick(float x) noexcept {
  const double delay = 0.001 * value(time) * sampleRate();
  const auto whole = static_cast<std::size_t>(delay);
  const auto fraction = static_cast<float>(delay - static_cast<double>(whole));

  const auto samplesAgo = [this](std::size_t n) {
    return line_[(writePosition_ + line_.size() - n) % line_.size()];
  };
  const float echo = samplesAgo(whole) + fraction * (samplesAgo(whole + 1) - samplesAgo(whole));

  line_[writePosition_] = x + echo * value(feedback);
  writePosition_ = (writePosition_ + 1) % line_.size();
  return x + (echo - x) * value(mix);
}

// ---------------------------------------------------------------------------
std::vector<std::shared_ptr<Pedal>> makePedals() {
  std::vector<std::shared_ptr<Pedal>> pedals;
  pedals.push_back(std::make_shared<Gate>());
  pedals.push_back(std::make_shared<Drive>());
  pedals.push_back(std::make_shared<Filter>());
  pedals.push_back(std::make_shared<Delay>());
  return pedals;
}

}  // namespace amp
