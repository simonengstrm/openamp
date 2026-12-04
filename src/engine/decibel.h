#pragma once
#include <algorithm>
#include <cmath>

namespace amp {

inline float dbToGain(float db) { return std::pow(10.0f, db / 20.0f); }

// Bottoms out at -120 dB instead of minus infinity.
inline float gainToDb(float gain) { return 20.0f * std::log10(std::max(gain, 1e-6f)); }

}  // namespace amp
