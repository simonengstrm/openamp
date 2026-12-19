#include "engine.h"

#include <algorithm>
#include <cmath>

#include "pedals.h"

#if defined(_M_X64) || defined(__SSE2__)
#include <xmmintrin.h>
#define AMP_HAS_SSE 1
#elif defined(__aarch64__)
#include <cstdint>
#define AMP_HAS_FPCR 1
#endif

namespace amp {

namespace {

// A fading echo ends in denormal numbers, which are up to a hundred times slower
// to compute with: silence would cost more than sound. Treat them as zero.
class ScopedFlushDenormals {
 public:
#ifdef AMP_HAS_SSE
  ScopedFlushDenormals() : saved_(_mm_getcsr()) { _mm_setcsr(saved_ | 0x8040); }
  ~ScopedFlushDenormals() { _mm_setcsr(saved_); }

 private:
  unsigned saved_;
#elif defined(AMP_HAS_FPCR)
  ScopedFlushDenormals() {
    asm volatile("mrs %0, fpcr" : "=r"(saved_));
    asm volatile("msr fpcr, %0" : : "r"(saved_ | (std::uint64_t{1} << 24)));
  }
  ~ScopedFlushDenormals() { asm volatile("msr fpcr, %0" : : "r"(saved_)); }

 private:
  std::uint64_t saved_;
#else
  ScopedFlushDenormals() {}
#endif
};

// Far above full scale, but low enough that no filter can overflow and get stuck.
constexpr float maxInput = 4.0f;

}  // namespace

Engine::Engine() : chain_(makePedals()) {}

void Engine::prepare(double sampleRate) {
  shifter_.prepare(sampleRate);
  chain_.prepare(sampleRate);
  gain_.prepare(sampleRate);
  muteGain_.prepare(sampleRate);
  limiter_.prepare(sampleRate);
}

void Engine::process(const float* in, float* out, std::size_t frames) noexcept {
  const ScopedFlushDenormals flushDenormals;
  const float gainTarget = gainTarget_.load(std::memory_order_relaxed);
  const float muteTarget = muted_.load(std::memory_order_relaxed) ? 0.0f : 1.0f;

  float inputPeak = 0.0f;
  float outputPeak = 0.0f;
  float limiterGain = 1.0f;

  for (std::size_t i = 0; i < frames; i++) {
    const float x = std::isfinite(in[i]) ? std::clamp(in[i], -maxInput, maxInput) : 0.0f;
    inputPeak = std::max(inputPeak, std::abs(x));
    out[i] = x;
  }

  // The tuner and the level check hear the strings as they are.
  recentInput_.write(out, frames);
  shifter_.process(out, frames, retune_.load(std::memory_order_relaxed));
  chain_.process(out, frames);

  for (std::size_t i = 0; i < frames; i++) {
    float y = out[i] * gain_.next(gainTarget);

    y = limiter_.process(y);
    limiterGain = std::min(limiterGain, limiter_.gain());

    y *= muteGain_.next(muteTarget);
    outputPeak = std::max(outputPeak, std::abs(y));
    out[i] = y;
  }

  // Not a true atomic max: a readMeters() landing between the load and the
  // store can bring back one stale peak, which a level meter can live with.
  inputPeak_.store(std::max(inputPeak_.load(std::memory_order_relaxed), inputPeak),
                   std::memory_order_relaxed);
  outputPeak_.store(std::max(outputPeak_.load(std::memory_order_relaxed), outputPeak),
                    std::memory_order_relaxed);
  limiterGain_.store(std::min(limiterGain_.load(std::memory_order_relaxed), limiterGain),
                     std::memory_order_relaxed);
}

Meters Engine::readMeters() {
  return {.inputPeak = inputPeak_.exchange(0.0f, std::memory_order_relaxed),
          .outputPeak = outputPeak_.exchange(0.0f, std::memory_order_relaxed),
          .limiterGain = limiterGain_.exchange(1.0f, std::memory_order_relaxed)};
}

}  // namespace amp
