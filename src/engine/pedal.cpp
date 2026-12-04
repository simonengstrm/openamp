#include "pedal.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace amp {

namespace {

float toPosition(const KnobSpec& spec, float value) {
  value = std::clamp(value, spec.min, spec.max);
  return spec.logarithmic ? std::log(value / spec.min) / std::log(spec.max / spec.min)
                          : (value - spec.min) / (spec.max - spec.min);
}

float toValue(const KnobSpec& spec, float position) {
  return spec.logarithmic ? spec.min * std::pow(spec.max / spec.min, position)
                          : spec.min + (spec.max - spec.min) * position;
}

}  // namespace

Pedal::Pedal(std::string type, std::string name, std::vector<KnobSpec> specs)
    : type_(std::move(type)),
      name_(std::move(name)),
      specs_(std::move(specs)),
      knobs_(specs_.size()) {
  for (std::size_t i = 0; i < specs_.size(); i++) setKnob(i, specs_[i].initial);
}

void Pedal::setKnob(std::size_t index, float value) {
  knobs_[index].target.store(toPosition(specs_[index], value), std::memory_order_relaxed);
}

float Pedal::knob(std::size_t index) const {
  return toValue(specs_[index], knobs_[index].target.load(std::memory_order_relaxed));
}

void Pedal::prepare(double sampleRate) {
  sampleRate_ = sampleRate;
  mix_.prepare(sampleRate);
  for (std::size_t i = 0; i < knobs_.size(); i++) {
    Knob& knob = knobs_[i];
    knob.position = knob.target.load(std::memory_order_relaxed);
    knob.value = toValue(specs_[i], knob.position);
    knob.smoother = SmoothedValue(knob.position);
    knob.smoother.prepare(sampleRate, specs_[i].smoothingSeconds);
  }
  onPrepare();
  reset();
}

void Pedal::process(float* samples, std::size_t frames) noexcept {
  const float mixTarget = isEnabled() ? 1.0f : 0.0f;

  for (std::size_t n = 0; n < frames; n++) {
    for (std::size_t i = 0; i < knobs_.size(); i++) {
      Knob& knob = knobs_[i];
      const float position = knob.smoother.next(knob.target.load(std::memory_order_relaxed));
      if (position == knob.position) continue;
      knob.position = position;
      knob.value = toValue(specs_[i], position);
    }

    const float mix = mix_.next(mixTarget);
    if (mix == 0.0f) {
      if (!silent_) reset();
      silent_ = true;
      continue;
    }
    silent_ = false;
    const float dry = samples[n];
    const float wet = tick(dry);
    samples[n] = mix == 1.0f ? wet : dry + mix * (wet - dry);
  }
}

}  // namespace amp
