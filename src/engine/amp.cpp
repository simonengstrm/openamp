#include "amp.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "decibel.h"

namespace amp {

namespace {

const std::vector<KnobSpec> ampKnobs = {
    {"gain", 0.0f, 10.0f, 5.0f},
    {"bass", 0.0f, 10.0f, 5.0f},
    {"mid", 0.0f, 10.0f, 5.0f},
    {"treble", 0.0f, 10.0f, 5.0f},
    {"presence", 0.0f, 10.0f, 4.0f},
    {"master", 0.0f, 10.0f, 4.0f},
    {"level", -40.0f, 0.0f, -12.0f, "dB"},
};

// All three stages together, from clean to more than anyone needs.
constexpr float minGainDb = 0.0f;
constexpr float maxGainDb = 60.0f;
constexpr float minMasterDb = -12.0f;
constexpr float maxMasterDb = 24.0f;
// Makes up for what the tone controls take away with everything in the middle, and
// for little gain, so that the gain knob changes the sound more than the volume.
constexpr float toneMakeupDb = 7.0f;
constexpr float cleanMakeupDb = 12.0f;
constexpr float maxPresence = 2.0f;
constexpr float maxSag = 0.3f;

float coefficientFor(double timeConstantSeconds, double sampleRate) {
  return static_cast<float>(1.0 - std::exp(-1.0 / (timeConstantSeconds * sampleRate)));
}

}  // namespace

Amp::Amp() : Pedal("builtin:Amp", "Amp", ampKnobs) {}

void Amp::OnePole::prepare(double frequency, double sampleRate) {
  coefficient = coefficientFor(1.0 / (2.0 * std::numbers::pi * frequency), sampleRate);
}

void Amp::onPrepare() {
  const double rate = Oversampler::factor * sampleRate();
  // Bass distorts into mud, so some of it goes first. The tone controls and the
  // cabinet put it back afterwards.
  tightness_.prepare(120.0, rate);
  for (OnePole& coupling : couplings_) coupling.prepare(25.0, rate);
  rolloffs_[0].prepare(9000.0, rate);
  rolloffs_[1].prepare(7000.0, rate);
  presence_.prepare(2500.0, rate);
  sagRise_ = coefficientFor(0.015, rate);
  sagFall_ = coefficientFor(0.15, rate);
  tone_.bass = -1.0f;
}

void Amp::reset() noexcept {
  oversampler_.reset();
  for (Tube& tube : tubes_) tube.reset();
  powerAmp_.reset();
  tightness_.state = presence_.state = 0.0f;
  for (OnePole& coupling : couplings_) coupling.state = 0.0f;
  for (OnePole& rolloff : rolloffs_) rolloff.state = 0.0f;
  std::ranges::fill(tone_.state, 0.0);
  sag_ = 0.0f;
}

float Amp::tick(float x) noexcept {
  const float gainDb = minGainDb + 0.1f * value(gain) * (maxGainDb - minGainDb);
  stageGain_ = dbToGain(gainDb / 3.0f);
  const float clean = 1.0f - 0.1f * value(gain);
  // Half of it before the power amp and half after, so that clean stays clean.
  const float halfMakeupDb = 0.5f * cleanMakeupDb * clean * clean;
  makeupGain_ = dbToGain(toneMakeupDb + halfMakeupDb);
  masterGain_ = dbToGain(minMasterDb + 0.1f * value(master) * (maxMasterDb - minMasterDb));
  presenceGain_ = 0.1f * value(presence) * maxPresence;
  if (value(bass) != tone_.bass || value(mid) != tone_.mid || value(treble) != tone_.treble) {
    tone_.set(value(bass), value(mid), value(treble), Oversampler::factor * sampleRate());
  }
  const float y = oversampler_.process(x, [this](float z) { return amplify(z); });
  return y * dbToGain(value(level) + halfMakeupDb);
}

float Amp::amplify(float x) noexcept {
  // Every stage turns the wave upside down, so that the next one clips the other
  // side earlier.
  x -= 0.7f * tightness_.low(x);
  x = couplings_[0].high(tubes_[0].process(stageGain_ * x));
  x = rolloffs_[0].low(x);
  x = couplings_[1].high(-tubes_[1].process(stageGain_ * x));
  x = rolloffs_[1].low(x);
  x = couplings_[2].high(-tubes_[2].process(stageGain_ * x));

  x = makeupGain_ * tone_.process(x);
  x += presenceGain_ * presence_.high(x);

  // The louder it plays, the less voltage is left to play with.
  const float headroom = 1.0f - maxSag * sag_;
  x = headroom * powerAmp_.process(masterGain_ * x / headroom);
  const float power = x * x;
  sag_ += (power - sag_) * (power > sag_ ? sagRise_ : sagFall_);
  return x;
}

// The transfer function of the circuit after the preamp, from Yeh and Smith,
// "Discretization of the '59 Fender Bassman Tone Stack" (2006), with the parts that
// Marshall put in. The names are those of the paper.
void Amp::ToneStack::set(float newBass, float newMid, float newTreble, double sampleRate) noexcept {
  bass = newBass;
  mid = newMid;
  treble = newTreble;

  constexpr double R1 = 220e3, R2 = 1e6, R3 = 22e3, R4 = 33e3;
  constexpr double C1 = 470e-12, C2 = 22e-9, C3 = 22e-9;
  constexpr double CCC = C1 * C2 * C3;
  const double t = 0.1 * treble;
  const double m = 0.1 * mid;
  // This one is a potentiometer that does little at first.
  const double l = (std::pow(10.0, 0.2 * bass) - 1.0) / 99.0;

  const double B1 = t * C1 * R1 + m * C3 * R3 + l * (C1 + C2) * R2 + (C1 + C2) * R3;
  const double B2 = t * C1 * (C2 + C3) * R1 * R4 - m * m * (C1 + C2) * C3 * R3 * R3 +
                    m * (C1 * C3 * R1 * R3 + (C1 + C2) * C3 * R3 * R3) +
                    l * (C1 * C2 * R1 * R2 + C1 * (C2 + C3) * R2 * R4) +
                    l * m * (C1 + C2) * C3 * R2 * R3 +
                    (C1 * C2 * R1 * R3 + C1 * (C2 + C3) * R3 * R4);
  const double B3 = CCC * (l * m * R2 * R3 * (R1 + R4) + (m - m * m) * R3 * R3 * (R1 + R4) +
                           t * (1.0 - m) * R1 * R3 * R4 + t * l * R1 * R2 * R4);
  const double A1 = C1 * (R1 + R3) + C2 * (R3 + R4) + C3 * R4 + m * C3 * R3 + l * (C1 + C2) * R2;
  const double A2 = m * (C1 * C3 * R1 * R3 - C2 * C3 * R3 * R4 + (C1 + C2) * C3 * R3 * R3) +
                    l * m * (C1 + C2) * C3 * R2 * R3 - m * m * (C1 + C2) * C3 * R3 * R3 +
                    l * (C1 * C2 * R2 * (R1 + R4) + (C1 + C2) * C3 * R2 * R4) +
                    (C1 * (C2 + C3) * R4 * (R1 + R3) + C1 * C2 * R1 * R3 + C2 * C3 * R3 * R4);
  const double A3 = CCC * (l * m * R2 * R3 * (R1 + R4) + (m - m * m) * R3 * R3 * (R1 + R4) -
                           m * R1 * R3 * R4 + l * R1 * R2 * R4 + R1 * R3 * R4);

  // Bilinear transform: s becomes c (1 - z) / (1 + z), z being a delay of one sample.
  const double c = 2.0 * sampleRate;
  const auto transform = [c](double s0, double s1, double s2, double s3, double* z) {
    s1 *= c;
    s2 *= c * c;
    s3 *= c * c * c;
    z[0] = s0 + s1 + s2 + s3;
    z[1] = 3.0 * s0 + s1 - s2 - 3.0 * s3;
    z[2] = 3.0 * s0 - s1 - s2 + 3.0 * s3;
    z[3] = s0 - s1 + s2 - s3;
  };
  transform(0.0, B1, B2, B3, b);
  transform(1.0, A1, A2, A3, a);
  const double scale = 1.0 / a[0];
  for (double& coefficient : b) coefficient *= scale;
  for (double& coefficient : a) coefficient *= scale;
}

float Amp::ToneStack::process(float x) noexcept {
  const double y = b[0] * x + state[0];
  state[0] = b[1] * x - a[1] * y + state[1];
  state[1] = b[2] * x - a[2] * y + state[2];
  state[2] = b[3] * x - a[3] * y;
  return static_cast<float>(y);
}

}  // namespace amp
