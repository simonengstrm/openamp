#include "latency_probe.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace amp {

namespace {

constexpr std::size_t burstFrames = 1024;
constexpr float burstLevel = 0.25f;  // -12 dBFS peak

// Unrelated noise correlates with a burst this long at up to roughly 0.15 over
// a second of lags, so anything above this is the burst itself.
constexpr double minCorrelation = 0.35;

}  // namespace

LatencyProbe::LatencyProbe(double sampleRate, double captureSeconds)
    : burst_(burstFrames),
      capture_(burstFrames + static_cast<std::size_t>(sampleRate * captureSeconds)) {
  // Noise rather than a click: its correlation peak is one sample wide and
  // survives background noise and the frequency response of the analog path.
  std::uint32_t state = 0x2F6E2B1u;
  for (float& sample : burst_) {
    state = state * 1664525u + 1013904223u;
    sample = burstLevel * (static_cast<float>(state >> 16) / 32767.5f - 1.0f);
  }
}

void LatencyProbe::start() noexcept {
  position_ = 0;
  running_.store(true, std::memory_order_release);
}

void LatencyProbe::process(const float* in, float* out, std::size_t frames) noexcept {
  if (!running_.load(std::memory_order_acquire)) {
    std::fill_n(out, frames, 0.0f);
    return;
  }

  for (std::size_t i = 0; i < frames; i++) {
    const float x = in[i];
    out[i] = position_ < burst_.size() ? burst_[position_] : 0.0f;
    if (position_ < capture_.size()) capture_[position_++] = x;
  }

  if (position_ == capture_.size()) running_.store(false, std::memory_order_release);
}

std::optional<LatencyProbe::Result> LatencyProbe::analyze() const {
  double burstEnergy = 0.0;
  for (const float b : burst_) burstEnergy += static_cast<double>(b) * b;

  Result best{0, 0.0f};
  for (std::size_t lag = 0; lag + burst_.size() <= capture_.size(); lag++) {
    double dot = 0.0;
    double energy = 0.0;
    for (std::size_t i = 0; i < burst_.size(); i++) {
      const double c = capture_[lag + i];
      dot += c * burst_[i];
      energy += c * c;
    }
    if (energy < 1e-12) continue;  // digital silence

    // Absolute value, because some interfaces invert polarity.
    const auto correlation = static_cast<float>(std::abs(dot) / std::sqrt(energy * burstEnergy));
    if (correlation > best.correlation) best = {lag, correlation};
  }

  if (best.correlation < minCorrelation) return std::nullopt;
  return best;
}

}  // namespace amp
