#include "pedal_chain.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace amp {

PedalChain::PedalChain(std::vector<PedalPtr> pedals)
    : pedals_(std::move(pedals)), active_(new Board(pedals_)) {}

PedalChain::~PedalChain() {
  delete pending_.load();
  delete retired_.load();
  delete active_;
}

void PedalChain::insert(std::size_t slot, PedalPtr pedal) {
  if (sampleRate_ > 0.0) pedal->prepare(sampleRate_);
  pedals_.insert(pedals_.begin() + static_cast<std::ptrdiff_t>(slot), std::move(pedal));
  publish();
}

void PedalChain::move(std::size_t from, std::size_t to) {
  if (from == to) return;
  PedalPtr pedal = std::move(pedals_[from]);
  pedals_.erase(pedals_.begin() + static_cast<std::ptrdiff_t>(from));
  pedals_.insert(pedals_.begin() + static_cast<std::ptrdiff_t>(to), std::move(pedal));
  publish();
}

void PedalChain::replace(std::size_t slot, PedalPtr pedal) {
  const Pedal& old = *pedals_[slot];
  for (std::size_t i = 0; i < pedal->knobs().size(); i++) {
    for (std::size_t j = 0; j < old.knobs().size(); j++) {
      const KnobSpec& now = pedal->knobs()[i];
      const KnobSpec& before = old.knobs()[j];
      // A knob left at its default follows a default edited in the script.
      const bool touched = std::abs(old.knob(j) - before.initial) > 1e-4f * (before.max - before.min);
      if (now.name == before.name && touched) pedal->setKnob(i, old.knob(j));
    }
  }
  pedal->setEnabled(old.isEnabled());
  if (sampleRate_ > 0.0) pedal->prepare(sampleRate_);
  pedals_[slot] = std::move(pedal);
  publish();
}

void PedalChain::remove(std::size_t slot) {
  pedals_.erase(pedals_.begin() + static_cast<std::ptrdiff_t>(slot));
  publish();
}

void PedalChain::set(std::vector<PedalPtr> pedals) {
  if (sampleRate_ > 0.0) {
    for (const PedalPtr& pedal : pedals) {
      if (std::ranges::find(pedals_, pedal) == pedals_.end()) pedal->prepare(sampleRate_);
    }
  }
  pedals_ = std::move(pedals);
  publish();
}

void PedalChain::publish() {
  collectGarbage();
  // If the audio thread never got to the previous list, nobody else has seen it.
  delete pending_.exchange(new Board(pedals_), std::memory_order_acq_rel);
}

void PedalChain::collectGarbage() { delete retired_.exchange(nullptr, std::memory_order_acquire); }

void PedalChain::prepare(double sampleRate) {
  sampleRate_ = sampleRate;
  fade_ = SmoothedValue(1.0f);
  fade_.prepare(sampleRate, 0.001);
  for (const PedalPtr& pedal : pedals_) pedal->prepare(sampleRate);
  delete pending_.exchange(nullptr);
  *active_ = pedals_;
}

void PedalChain::process(float* samples, std::size_t frames) noexcept {
  const bool changing = pending_.load(std::memory_order_relaxed) != nullptr &&
                        retired_.load(std::memory_order_relaxed) == nullptr;
  float fadeTarget = changing ? 0.0f : 1.0f;
  if (changing && fade_.current() == 0.0f) {
    Board* old = std::exchange(active_, pending_.exchange(nullptr, std::memory_order_acq_rel));
    retired_.store(old, std::memory_order_release);
    fadeTarget = 1.0f;
  }

  for (const PedalPtr& pedal : *active_) pedal->process(samples, frames);

  if (fade_.current() == 1.0f && fadeTarget == 1.0f) return;
  for (std::size_t i = 0; i < frames; i++) samples[i] *= fade_.next(fadeTarget);
}

}  // namespace amp
