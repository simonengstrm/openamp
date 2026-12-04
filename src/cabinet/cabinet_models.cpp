#include "cabinet_models.h"

#include <cmath>
#include <cstddef>
#include <numbers>

namespace amp {

namespace {

// High enough for the filters to have the shape they have on paper.
constexpr double modelRate = 96000.0;
constexpr std::size_t modelSamples = 6000;  // 62 ms

struct Bump {
  double frequency;
  double db;
  double q;
};

// The sound from the other speakers, the back or the floor: later, quieter and
// duller than that from the speaker right at the microphone.
struct Reflection {
  double ms;
  double gain;
  double highest;
};

struct Curve {
  const char* name;
  double lowest;  // below this the speaker moves but makes little sound
  double boom;    // the Q there
  std::vector<Bump> bumps;
  double highest;  // above this the cone is too heavy to follow
  std::vector<Reflection> reflections;
};

const std::vector<Curve> curves = {
    // Heavy and tight, with the bark in the upper middle that rock is made of.
    {"4x12 closed",
     75.0,
     1.1,
     {{115.0, 4.0, 1.2},
      {400.0, -4.5, 0.8},
      {1300.0, 1.5, 2.0},
      {1750.0, -2.0, 4.0},
      {2500.0, 6.0, 1.6},
      {3300.0, -2.5, 5.0},
      {3900.0, 3.0, 4.0}},
     5000.0,
     {{0.45, 0.22, 2500.0}, {0.9, 0.16, 1800.0}, {3.1, 0.10, 1500.0}}},
    // Clear, with sparkle on top and a hollow middle.
    {"2x12 open",
     90.0,
     0.8,
     {{140.0, 2.5, 1.0},
      {520.0, -3.5, 0.9},
      {1600.0, 2.0, 2.0},
      {2300.0, -2.0, 4.0},
      {3300.0, 6.0, 1.4},
      {4600.0, -2.0, 5.0}},
     6200.0,
     {{0.6, 0.18, 3000.0}, {1.7, -0.14, 1200.0}, {4.0, 0.08, 1800.0}}},
    // Small and full of middle. The open back cancels the lowest notes.
    {"1x12 combo",
     105.0,
     0.9,
     {{190.0, 3.0, 1.0},
      {800.0, 2.5, 0.8},
      {1500.0, -1.5, 4.0},
      {2300.0, 4.0, 1.3},
      {3200.0, -3.0, 4.0},
      {4200.0, 2.0, 4.0}},
     4800.0,
     {{1.3, -0.2, 900.0}, {2.6, 0.10, 1800.0}}},
};

// Filters from Robert Bristow-Johnson's "Audio EQ Cookbook".
class Biquad {
 public:
  static Biquad lowpass(double frequency, double q) {
    const Angle w(frequency, q);
    const double b = 1.0 - w.cosine;
    return {0.5 * b, b, 0.5 * b, 1.0 + w.alpha, -2.0 * w.cosine, 1.0 - w.alpha};
  }
  static Biquad highpass(double frequency, double q) {
    const Angle w(frequency, q);
    const double b = 1.0 + w.cosine;
    return {0.5 * b, -b, 0.5 * b, 1.0 + w.alpha, -2.0 * w.cosine, 1.0 - w.alpha};
  }
  static Biquad bump(const Bump& bump) {
    const Angle w(bump.frequency, bump.q);
    const double a = std::pow(10.0, bump.db / 40.0);
    return {1.0 + w.alpha * a, -2.0 * w.cosine, 1.0 - w.alpha * a,
            1.0 + w.alpha / a, -2.0 * w.cosine, 1.0 - w.alpha / a};
  }

  void filter(std::vector<double>& samples) const {
    double s1 = 0.0, s2 = 0.0;
    for (double& x : samples) {
      const double y = b0_ * x + s1;
      s1 = b1_ * x - a1_ * y + s2;
      s2 = b2_ * x - a2_ * y;
      x = y;
    }
  }

 private:
  struct Angle {
    double cosine, alpha;
    Angle(double frequency, double q) {
      const double w = 2.0 * std::numbers::pi * frequency / modelRate;
      cosine = std::cos(w);
      alpha = std::sin(w) / (2.0 * q);
    }
  };

  Biquad(double b0, double b1, double b2, double a0, double a1, double a2)
      : b0_(b0 / a0), b1_(b1 / a0), b2_(b2 / a0), a1_(a1 / a0), a2_(a2 / a0) {}

  double b0_, b1_, b2_, a1_, a2_;
};

ImpulseResponse render(const Curve& curve) {
  std::vector<double> direct(modelSamples);
  direct[0] = 1.0;
  Biquad::highpass(curve.lowest, curve.boom).filter(direct);
  for (const Bump& bump : curve.bumps) Biquad::bump(bump).filter(direct);
  // A Butterworth of sixth order: an octave up there is hardly anything left.
  for (const double q : {0.518, 0.707, 1.932}) Biquad::lowpass(curve.highest, q).filter(direct);

  std::vector<double> sum = direct;
  for (const Reflection& reflection : curve.reflections) {
    std::vector<double> late(modelSamples);
    const auto delay = static_cast<std::size_t>(0.001 * reflection.ms * modelRate);
    for (std::size_t i = delay; i < modelSamples; i++)
      late[i] = reflection.gain * direct[i - delay];
    Biquad::lowpass(reflection.highest, 0.6).filter(late);
    for (std::size_t i = 0; i < modelSamples; i++) sum[i] += late[i];
  }

  ImpulseResponse response{.sampleRate = modelRate};
  for (const double x : sum) response.samples.push_back(static_cast<float>(x));
  return response;
}

}  // namespace

const std::vector<CabinetModel>& cabinetModels() {
  static const std::vector<CabinetModel> models = [] {
    std::vector<CabinetModel> all;
    for (const Curve& curve : curves) all.push_back({curve.name, render(curve)});
    return all;
  }();
  return models;
}

}  // namespace amp
