#pragma once
#include <algorithm>
#include <atomic>
#include <cstddef>
#include <span>
#include <vector>

namespace amp {

// The last moments of a signal, for looking at it outside the audio thread. One
// thread writes and never waits; another copies out whatever is the latest.
class RecentSamples {
 public:
  // The most that can be copied at once: 170 ms at the highest rate we run at. Only
  // half of what is kept, so the writer isn't overwriting what is being copied.
  static constexpr std::size_t maxCopy = 1 << 15;

  RecentSamples() : samples_(2 * maxCopy) {}

  // Audio thread.
  void write(const float* samples, std::size_t count) noexcept {
    std::size_t at = written_.load(std::memory_order_relaxed);
    for (std::size_t i = 0; i < count; i++, at++) {
      samples_[at % samples_.size()].store(samples[i], std::memory_order_relaxed);
    }
    written_.store(at, std::memory_order_release);
  }

  // Oldest first. Silence for the time before the first sample.
  void copyLatest(std::span<float> out) const {
    const std::size_t count = std::min(out.size(), maxCopy);
    std::fill(out.begin(), out.end(), 0.0f);
    // Before the first sample, this wraps around, and so does the index.
    const std::size_t begin = written_.load(std::memory_order_acquire) - count;
    for (std::size_t i = 0; i < count; i++) {
      out[out.size() - count + i] =
          samples_[(begin + i) % samples_.size()].load(std::memory_order_relaxed);
    }
  }

 private:
  std::vector<std::atomic<float>> samples_;
  std::atomic<std::size_t> written_{0};
};

}  // namespace amp
