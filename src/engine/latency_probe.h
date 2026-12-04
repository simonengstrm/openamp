#pragma once
#include <atomic>
#include <cstddef>
#include <optional>
#include <vector>

namespace amp {

// Measures real round-trip latency: plays a short noise burst and looks for it
// in the input. Needs the output wired back to the input. Unlike the numbers a
// driver reports, this includes the converters and every hidden buffer.
class LatencyProbe {
 public:
  struct Result {
    std::size_t frames;  // round trip, in sample frames
    float correlation;   // 0..1, how closely the returned burst matched
  };

  explicit LatencyProbe(double sampleRate, double captureSeconds = 1.0);

  // Control thread: start() a run, wait for done(), then analyze().
  void start() noexcept;
  bool done() const noexcept { return !running_.load(std::memory_order_acquire); }
  // Empty if the burst never showed up in the input.
  std::optional<Result> analyze() const;

  // Audio thread. Outputs the burst followed by silence, never the input.
  void process(const float* in, float* out, std::size_t frames) noexcept;

 private:
  std::vector<float> burst_;
  std::vector<float> capture_;
  std::size_t position_ = 0;
  std::atomic<bool> running_{false};
};

}  // namespace amp
