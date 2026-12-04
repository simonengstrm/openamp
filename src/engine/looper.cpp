#include "looper.h"

#include <algorithm>
#include <string>

namespace amp {

namespace {

// Shorter than this, the first recording was an accident.
constexpr double minSeconds = 0.1;
constexpr double fadeSeconds = 0.005;

std::vector<KnobSpec> levelKnobs() {
  std::vector<KnobSpec> knobs;
  for (std::size_t i = 1; i <= Looper::trackCount; i++) {
    knobs.push_back(
        {.name = "level " + std::to_string(i), .min = 0.0f, .max = 2.0f, .initial = 1.0f});
  }
  return knobs;
}

}  // namespace

Looper::Looper(double roundTripSeconds)
    : Pedal("builtin:Looper", "Looper", levelKnobs()), roundTripSeconds_(roundTripSeconds) {}

void Looper::press(std::size_t track) {
  const bool wasStopped = !isEnabled();
  setEnabled(true);
  // Someone who starts a recorded track wants to hear it, not to record over it.
  if (wasStopped && state(track) != State::empty) return;
  setMuted(track, false);
  commands_.fetch_or(1u << track, std::memory_order_relaxed);
}

void Looper::clear(std::size_t track) {
  commands_.fetch_or(1u << (trackCount + track), std::memory_order_relaxed);
}

void Looper::clearAll() {
  for (std::size_t i = 0; i < trackCount; i++) clear(i);
}

void Looper::setMuted(std::size_t track, bool muted) {
  muted_[track].store(muted, std::memory_order_relaxed);
}

bool Looper::isMuted(std::size_t track) const {
  return muted_[track].load(std::memory_order_relaxed);
}

Looper::State Looper::state(std::size_t track) const {
  return states_[track].load(std::memory_order_relaxed);
}

bool Looper::hasRecording() const {
  return std::ranges::any_of(states_, [](const std::atomic<State>& state) {
    return state.load(std::memory_order_relaxed) != State::empty;
  });
}

void Looper::onPrepare() {
  latency_ = static_cast<std::size_t>(roundTripSeconds_ * sampleRate());
  for (Track& track : tracks_) {
    track.samples.assign(static_cast<std::size_t>(maxSeconds * sampleRate()), 0.0f);
    track.input.prepare(sampleRate(), fadeSeconds);
    track.level.prepare(sampleRate(), fadeSeconds);
    empty(track);
  }
  publish();
}

// Off, but not forgotten.
void Looper::reset() noexcept {
  position_ = 0;
  for (Track& track : tracks_) {
    track.input.jumpTo(0.0f);
    if (track.isClearing) empty(track);
  }
}

void Looper::beginBlock() noexcept {
  if (const std::uint32_t commands = commands_.exchange(0, std::memory_order_relaxed)) {
    for (std::size_t i = 0; i < trackCount; i++) {
      Track& track = tracks_[i];
      if (!(commands & (1u << (trackCount + i))) || track.state == State::empty) continue;
      // The first recording isn't heard yet, and nothing is while the looper is off.
      if (length_ == 0 || !isEnabled()) {
        empty(track);
      } else {
        track.isClearing = true;
        track.state = State::playing;
      }
    }
    for (std::size_t i = 0; i < trackCount; i++) {
      if (commands & (1u << i)) handlePress(tracks_[i]);
    }
  }
  if (!isEnabled()) stopRecording();
  publish();
}

void Looper::handlePress(Track& track) noexcept {
  if (track.isClearing) empty(track);
  const bool wasRecording = track.isRecording();
  // Only one track records at a time, so pressing the next one also ends the last one.
  stopRecording();
  if (!wasRecording) start(track);
}

void Looper::start(Track& track) noexcept {
  if (length_ == 0) {
    position_ = 0;
    track.start = 0;
    track.shift = 0;  // there is nothing yet to be late for
    track.state = State::recording;
    return;
  }
  track.shift = latency_ % length_;
  if (track.state == State::playing) {
    track.state = State::overdubbing;
    return;
  }
  track.start = (position_ + length_ - track.shift) % length_;
  track.state = State::recording;
}

void Looper::stopRecording() noexcept {
  if (length_ == 0) {
    finishFirst();
    return;
  }
  for (Track& track : tracks_) {
    if (track.isRecording()) track.state = State::playing;
  }
}

void Looper::finishFirst() noexcept {
  const auto first = std::ranges::find_if(tracks_, &Track::isRecording);
  if (first == tracks_.end()) return;
  if (static_cast<double>(position_) < minSeconds * sampleRate()) {
    empty(*first);
    return;
  }
  length_ = position_;
  position_ = 0;
  first->state = State::playing;
}

void Looper::empty(Track& track) noexcept {
  track.state = State::empty;
  track.isClearing = false;
  track.start = 0;
  track.filled = 0;
  track.input.jumpTo(0.0f);
  const bool isLast =
      std::ranges::all_of(tracks_, [](const Track& other) { return other.state == State::empty; });
  if (isLast) length_ = position_ = 0;
}

bool Looper::isWritten(const Track& track, std::size_t index) const noexcept {
  const std::size_t distance =
      index >= track.start ? index - track.start : index + length_ - track.start;
  return distance < track.filled;
}

// Adds the input to the track. When a recording ends, it fades out over the beginning
// of itself, which was faded in: so the end runs into the start without a seam.
void Looper::record(Track& track, float x) noexcept {
  const float gain = track.input.next(track.isRecording() ? 1.0f : 0.0f);
  if (gain == 0.0f) {
    // Ended early, the rest of the round is silence. Not all at once, which would take
    // too long, but well before the loop gets there.
    for (int i = 0; i < 64 && track.filled < length_; i++) {
      track.samples[(track.start + track.filled++) % length_] = 0.0f;
    }
    return;
  }
  const std::size_t at =
      position_ >= track.shift ? position_ - track.shift : position_ + length_ - track.shift;
  if (isWritten(track, at)) {
    track.samples[at] += gain * x;
    return;
  }
  track.samples[at] = gain * x;
  track.filled++;
  if (track.filled == length_ && track.state == State::recording) track.state = State::playing;
}

float Looper::tick(float x) noexcept {
  if (length_ == 0) {
    for (Track& track : tracks_) {
      if (!track.isRecording()) continue;
      track.samples[position_++] = track.input.next(1.0f) * x;
      track.filled = position_;
      if (position_ == track.samples.size()) finishFirst();
      break;
    }
    return x;
  }

  float y = x;
  for (std::size_t i = 0; i < trackCount; i++) {
    Track& track = tracks_[i];
    if (track.state == State::empty) continue;
    const bool isSilent = track.isClearing || muted_[i].load(std::memory_order_relaxed);
    const float level = track.level.next(isSilent ? 0.0f : value(i));
    if (isWritten(track, position_)) y += level * track.samples[position_];
    record(track, x);
    if (track.isClearing && level == 0.0f) empty(track);
  }
  if (length_ > 0 && ++position_ >= length_) position_ = 0;
  return y;
}

void Looper::publish() noexcept {
  for (std::size_t i = 0; i < trackCount; i++) {
    const Track& track = tracks_[i];
    states_[i].store(track.isClearing ? State::empty : track.state, std::memory_order_relaxed);
  }
  loopSeconds_.store(static_cast<double>(length_) / sampleRate(), std::memory_order_relaxed);
  positionSeconds_.store(static_cast<double>(position_) / sampleRate(), std::memory_order_relaxed);
}

}  // namespace amp
