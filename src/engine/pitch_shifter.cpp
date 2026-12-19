#include "pitch_shifter.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace amp {

void PitchShifter::prepare(double sampleRate) {
  const auto samples = [&](double seconds) {
    return std::max<std::size_t>(1, static_cast<std::size_t>(std::lround(seconds * sampleRate)));
  };
  window_ = samples(0.004);
  // A little more than one wave of the lowest string, to be sure to find a fit.
  searchLength_ = samples(0.014);
  shortestJump_ = samples(0.0015);
  searchStep_ =
      std::max<std::size_t>(1, static_cast<std::size_t>(std::lround(sampleRate / 16000.0)));

  const std::size_t fadeLength = samples(0.012);
  fadeCurve_.resize(fadeLength);
  for (std::size_t i = 0; i < fadeLength; i++) {
    const double x = static_cast<double>(i + 1) / static_cast<double>(fadeLength + 1);
    fadeCurve_[i] = static_cast<float>(0.5 - 0.5 * std::cos(std::numbers::pi * x));
  }

  // limitsFor() stays within 50 ms at a whole octave either way.
  std::size_t size = 1;
  while (size < samples(0.08)) size *= 2;
  history_.assign(size, 0.0f);
  mask_ = size - 1;
  newest_ = 0;
  head_ = {};
  next_ = {};
  fade_ = 0;
}

PitchShifter::Limits PitchShifter::limitsFor(double rate) const {
  // How far a head moves on while it fades out.
  const double drift = std::abs(1.0 - rate) * static_cast<double>(fadeCurve_.size());
  // Never so short that the next jump comes before the fade is over.
  const std::size_t shortest =
      std::max(shortestJump_, static_cast<std::size_t>(std::ceil(drift)) + 2);
  const std::size_t longest = shortest + searchLength_;
  // Room for what is compared and for the interpolation. Going up, the head catches up
  // with the input, also while it fades out.
  const double lowest = static_cast<double>(window_) + 4.0 + (rate > 1.0 ? drift : 0.0);
  return {lowest, lowest + static_cast<double>(longest), shortest, longest};
}

float PitchShifter::read(double delay) const {
  const auto whole = static_cast<std::size_t>(delay);
  const auto t = static_cast<float>(delay - static_cast<double>(whole));
  const float now = at(whole);
  if (t == 0.0f) return now;
  // A curve through four samples: smoother than a straight line between two.
  const float newer = at(whole - 1);
  const float older = at(whole + 1);
  const float oldest = at(whole + 2);
  const float c1 = 0.5f * (older - newer);
  const float c2 = newer - 2.5f * now + 2.0f * older - 0.5f * oldest;
  const float c3 = 0.5f * (oldest - newer) + 1.5f * (now - older);
  return ((c3 * t + c2) * t + c1) * t + now;
}

// How much the sound around `to` looks like that around `from`, both as far back as
// they say. Up to 1, when it is the same apart from how loud.
float PitchShifter::score(std::size_t from, std::size_t to, std::size_t step) const {
  float together = 0.0f;
  float energy = 1e-12f;
  for (std::size_t k = 0; k < 2 * window_; k += step) {
    const float a = at(from - window_ + k);
    const float b = at(to - window_ + k);
    together += a * b;
    energy += b * b;
  }
  return together / std::sqrt(energy);
}

void PitchShifter::fadeTo(Head next) {
  // Two sounds that are only partly alike are quieter together than each of them. The
  // fade makes up for that, so that a chord doesn't dip at every jump.
  const auto from = std::max(window_, static_cast<std::size_t>(std::lround(head_.delay)));
  const auto to = std::max(window_, static_cast<std::size_t>(std::lround(next.delay)));
  float together = 0.0f;
  float a2 = 1e-12f;
  float b2 = 1e-12f;
  for (std::size_t k = 0; k < 2 * window_; k++) {
    const float a = at(from - window_ + k);
    const float b = at(to - window_ + k);
    together += a * b;
    a2 += a * a;
    b2 += b * b;
  }
  alike_ = std::clamp(together / std::sqrt(a2 * b2), 0.0f, 1.0f);
  next_ = next;
  fade_ = 1;
}

std::size_t PitchShifter::bestJump(double delay, bool towardsNewer, std::size_t shortest,
                                   std::size_t longest) const {
  const auto from = static_cast<std::size_t>(std::lround(delay));
  const float span = static_cast<float>(std::max<std::size_t>(1, longest - shortest));
  const auto weighed = [&](std::size_t jump, std::size_t step) {
    const float fit = score(from, towardsNewer ? from - jump : from + jump, step);
    // A longer jump means fewer of them, and towards newer input less delay too. All
    // else being equal, that one.
    const float bonus = 0.03f * static_cast<float>(jump - shortest) / span;
    return fit + bonus * std::abs(fit);
  };

  // Roughly first, then exactly around the best.
  std::size_t best = shortest;
  float bestScore = -1e30f;
  for (std::size_t jump = shortest; jump <= longest; jump += searchStep_) {
    if (const float s = weighed(jump, searchStep_); s > bestScore) {
      bestScore = s;
      best = jump;
    }
  }
  const std::size_t from2 = std::max(shortest, best - std::min(best, searchStep_));
  const std::size_t to2 = std::min(longest, best + searchStep_);
  bestScore = -1e30f;
  for (std::size_t jump = from2; jump <= to2; jump++) {
    if (const float s = weighed(jump, 1); s > bestScore) {
      bestScore = s;
      best = jump;
    }
  }
  return best;
}

void PitchShifter::process(float* samples, std::size_t frames, int semitones) noexcept {
  semitones = std::clamp(semitones, -maxSemitones, maxSemitones);
  const double rate = std::exp2(static_cast<double>(semitones) / 12.0);  // exactly 1 at 0
  const Limits limits = limitsFor(rate);

  for (std::size_t i = 0; i < frames; i++) {
    newest_ = (newest_ + 1) & mask_;
    history_[newest_] = samples[i];

    if (fade_ == 0) {
      if (head_.rate != rate) {
        // Over to another pitch, or back to the one played.
        double delay = 0.0;
        if (rate != 1.0) {
          delay = head_.rate != 1.0 ? std::clamp(head_.delay, limits.lowest, limits.highest)
                  : rate < 1.0      ? limits.lowest
                                    : limits.highest;
        }
        fadeTo({delay, rate});
      } else if (rate < 1.0 && head_.delay >= limits.highest) {
        const std::size_t jump =
            bestJump(head_.delay, true, limits.shortestJump, limits.longestJump);
        fadeTo({head_.delay - static_cast<double>(jump), rate});
      } else if (rate > 1.0 && head_.delay <= limits.lowest) {
        const std::size_t jump =
            bestJump(head_.delay, false, limits.shortestJump, limits.longestJump);
        fadeTo({head_.delay + static_cast<double>(jump), rate});
      }
    }

    float y = read(head_.delay);
    head_.delay += 1.0 - head_.rate;
    if (fade_ > 0) {
      const float in = fadeCurve_[fade_ - 1];
      const float out = 1.0f - in;
      const float level = std::sqrt(in * in + out * out + 2.0f * in * out * alike_);
      y = (out * y + in * read(next_.delay)) / level;
      next_.delay += 1.0 - next_.rate;
      if (++fade_ > fadeCurve_.size()) {
        head_ = next_;
        fade_ = 0;
      }
    }
    samples[i] = y;
  }
}

}  // namespace amp
