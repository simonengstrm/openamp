// Runs the engine offline, without an audio device.

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <memory>
#include <new>
#include <numbers>
#include <optional>
#include <random>
#include <span>
#include <string_view>
#include <vector>

#include "cabinet/cabinet_models.h"
#include "engine/amp.h"
#include "engine/cabinet.h"
#include "engine/engine.h"
#include "engine/latency_probe.h"
#include "engine/pedals.h"
#include "text/print.h"
#include "tuner/pitch_detector.h"

// Counts heap use, to prove that the audio path makes none.
static std::size_t heapCalls = 0;

void* operator new(std::size_t size) {
  heapCalls++;
  if (void* memory = std::malloc(size ? size : 1)) return memory;
  throw std::bad_alloc{};
}
void operator delete(void* memory) noexcept {
  if (memory) heapCalls++;
  std::free(memory);
}
void operator delete(void* memory, std::size_t) noexcept { operator delete(memory); }

namespace {

constexpr double sampleRate = 48000.0;
int failures = 0;

#define CHECK(condition)                                             \
  do {                                                               \
    if (!(condition)) {                                              \
      amp::println("  FAILED line {}: {}", __LINE__, #condition);    \
      failures++;                                                    \
    }                                                                \
  } while (false)

std::vector<float> sine(double frequency, float level, std::size_t frames) {
  std::vector<float> samples(frames);
  for (std::size_t i = 0; i < frames; i++) {
    samples[i] = level * static_cast<float>(std::sin(2.0 * std::numbers::pi * frequency *
                                                     static_cast<double>(i) / sampleRate));
  }
  return samples;
}

// Feeds `input` through in blocks, the way an audio device would.
std::vector<float> run(amp::Engine& engine, const std::vector<float>& input,
                       std::size_t blockSize = 64) {
  std::vector<float> output(input.size());
  for (std::size_t i = 0; i < input.size(); i += blockSize) {
    engine.process(input.data() + i, output.data() + i, std::min(blockSize, input.size() - i));
  }
  return output;
}

float peak(const std::vector<float>& samples, std::size_t from = 0) {
  float result = 0.0f;
  for (std::size_t i = from; i < samples.size(); i++) result = std::max(result, std::abs(samples[i]));
  return result;
}

// An unmuted engine whose fade-in has finished.
void makeLive(amp::Engine& engine) {
  engine.prepare(sampleRate);
  engine.setMuted(false);
  run(engine, std::vector<float>(48000));
}

// The whole rig: the amp and its cabinet after the pedals.
void addAmp(amp::Engine& engine) {
  const amp::CabinetModel& model = amp::cabinetModels().front();
  engine.chain().insert(engine.chain().size(), std::make_shared<amp::Amp>());
  engine.chain().insert(engine.chain().size(),
                        std::make_shared<amp::Cabinet>("cabinet", model.name, model.response));
}

void startsMuted() {
  amp::Engine engine;
  engine.prepare(sampleRate);
  CHECK(engine.isMuted());
  CHECK(peak(run(engine, sine(440.0, 0.5f, 4800))) == 0.0f);
}

void unityGainIsBitExact() {
  amp::Engine engine;
  makeLive(engine);
  const auto input = sine(440.0, 0.8f, 4800);
  CHECK(run(engine, input) == input);
}

void gainIsApplied() {
  amp::Engine engine;
  makeLive(engine);
  engine.setGainDb(6.0f);
  const auto output = run(engine, sine(440.0, 0.1f, 48000));
  CHECK(std::abs(peak(output, 24000) - 0.1f * amp::dbToGain(6.0f)) < 1e-3f);
}

void muteFadesAndReachesZero() {
  amp::Engine engine;
  makeLive(engine);
  engine.setMuted(true);
  const auto output = run(engine, std::vector<float>(9600, 0.5f));
  float largestStep = std::abs(output[0] - 0.5f);
  for (std::size_t i = 1; i < output.size(); i++) {
    largestStep = std::max(largestStep, std::abs(output[i] - output[i - 1]));
  }
  CHECK(largestStep < 0.01f);
  CHECK(output.back() == 0.0f);
}

void limiterHoldsTheCeiling() {
  amp::Engine engine;
  makeLive(engine);
  engine.setGainDb(40.0f);
  const auto output = run(engine, sine(110.0, 1.0f, 48000));
  CHECK(peak(output) <= amp::Limiter::ceiling + 1e-6f);
  CHECK(engine.readMeters().limiterGain < 0.02f);
}

void survivesNonFiniteInput() {
  amp::Engine engine;
  makeLive(engine);
  auto input = sine(440.0, 0.5f, 96000);
  input[100] = std::numeric_limits<float>::quiet_NaN();
  input[200] = std::numeric_limits<float>::infinity();
  input[300] = -std::numeric_limits<float>::infinity();
  input[400] = std::numeric_limits<float>::max();
  const auto output = run(engine, input);
  CHECK(std::ranges::all_of(output, [](float y) { return std::isfinite(y); }));
  CHECK(peak(output) <= amp::Limiter::ceiling + 1e-6f);
  CHECK(peak(output, 90000) > 0.49f);  // and the sound comes back
}

void blockSizeDoesNotMatter() {
  const auto input = sine(220.0, 1.0f, 9600);
  std::vector<std::vector<float>> outputs;
  for (const std::size_t blockSize : {1, 64, 441, 9600}) {
    amp::Engine engine;
    addAmp(engine);
    engine.prepare(sampleRate);
    engine.setMuted(false);
    engine.setGainDb(12.0f);
    engine.setRetune(-2);
    for (std::size_t i = 0; i < engine.chain().size(); i++) engine.chain().at(i).setEnabled(true);
    outputs.push_back(run(engine, input, blockSize));
  }
  for (const auto& output : outputs) CHECK(output == outputs.front());
}

void processingNeverTouchesTheHeap() {
  amp::Engine engine;
  amp::LatencyProbe probe(sampleRate);
  addAmp(engine);
  engine.prepare(sampleRate);
  engine.setMuted(false);
  for (std::size_t i = 0; i < engine.chain().size(); i++) engine.chain().at(i).setEnabled(true);
  const std::vector<float> input(64, 0.5f);
  std::vector<float> output(64);

  std::size_t whileProcessing = 0;
  probe.start();
  for (int i = 0; i < 1000; i++) {
    if (i == 500) engine.chain().move(0, 3);
    if (i == 700) engine.chain().at(0).setEnabled(false);
    if (i == 300) engine.setRetune(-3);
    if (i == 800) engine.setRetune(5);
    const std::size_t before = heapCalls;
    engine.process(input.data(), output.data(), input.size());
    probe.process(input.data(), output.data(), input.size());
    whileProcessing += heapCalls - before;
  }
  CHECK(whileProcessing == 0);
}

// ---------------------------------------------------------------------------
// Pedals, each on its own
// ---------------------------------------------------------------------------

// Switches a pedal on and waits until it is fully faded in.
void switchOn(amp::Pedal& pedal) {
  pedal.prepare(sampleRate);
  pedal.setEnabled(true);
  std::vector<float> silence(48000);
  pedal.process(silence.data(), silence.size());
}

std::vector<float> through(amp::Pedal& pedal, std::vector<float> samples) {
  pedal.process(samples.data(), samples.size());
  return samples;
}

float levelDb(const std::vector<float>& samples, std::size_t from) {
  return amp::gainToDb(peak(samples, from));
}

void knobsKeepTheirUnits() {
  auto pedals = amp::makePedals();
  pedals.push_back(std::make_shared<amp::Amp>());
  for (const auto& pedal : pedals) {
    for (std::size_t i = 0; i < pedal->knobs().size(); i++) {
      const amp::KnobSpec& spec = pedal->knobs()[i];
      const float tolerance = 1e-4f * (spec.max - spec.min);
      CHECK(std::abs(pedal->knob(i) - spec.initial) < tolerance);
      pedal->setKnob(i, spec.max * 2.0f + 100.0f);
      CHECK(std::abs(pedal->knob(i) - spec.max) < tolerance);
      pedal->setKnob(i, spec.min);
      CHECK(std::abs(pedal->knob(i) - spec.min) < tolerance);
    }
  }
}

void gateStopsHumButNotNotes() {
  amp::Gate gate;
  gate.setKnob(amp::Gate::threshold, -50.0f);
  switchOn(gate);

  const auto hum = through(gate, sine(50.0, amp::dbToGain(-60.0f), 48000));
  CHECK(levelDb(hum, 0) < -110.0f);

  // A low E well above the threshold passes untouched, with no chatter.
  const auto note = sine(82.4, amp::dbToGain(-20.0f), 48000);
  const auto gated = through(gate, note);
  float difference = 0.0f;
  for (std::size_t i = 4800; i < note.size(); i++) {
    difference = std::max(difference, std::abs(gated[i] - note[i]));
  }
  CHECK(difference < 1e-5f);

  // And the hum is gone again once the note has stopped.
  CHECK(levelDb(through(gate, sine(50.0, amp::dbToGain(-60.0f), 96000)), 72000) < -90.0f);
}

void driveCompressesAndRespectsItsLevel() {
  amp::Drive drive;
  drive.setKnob(amp::Drive::gain, 30.0f);
  drive.setKnob(amp::Drive::level, -10.0f);
  drive.setKnob(amp::Drive::tone, 10000.0f);
  switchOn(drive);
  const float quiet = levelDb(through(drive, sine(220.0, amp::dbToGain(-30.0f), 48000)), 24000);
  const float loud = levelDb(through(drive, sine(220.0, amp::dbToGain(-6.0f), 48000)), 24000);
  CHECK(loud <= -10.0f + 0.01f);
  CHECK(loud > -10.5f);
  CHECK(loud - quiet < 3.0f);  // 24 dB apart on the way in
}

void filterFollowsItsCurve() {
  amp::Filter filter;
  filter.setKnob(amp::Filter::cutoff, 1000.0f);
  filter.setKnob(amp::Filter::resonance, std::numbers::sqrt2_v<float> / 2.0f);
  switchOn(filter);
  const auto response = [&](double frequency) {
    return levelDb(through(filter, sine(frequency, 1.0f, 48000)), 24000);
  };
  // The textbook second-order Butterworth.
  CHECK(std::abs(response(100.0)) < 0.1f);
  CHECK(std::abs(response(1000.0) + 3.0f) < 0.1f);
  CHECK(std::abs(response(4000.0) + 24.1f) < 1.5f);
  filter.setKnob(amp::Filter::resonance, 10.0f);
  response(1000.0);
  CHECK(std::abs(response(1000.0) - 20.0f) < 0.2f);
}

void delayRepeatsOnTime() {
  amp::Delay delay;
  delay.setKnob(amp::Delay::time, 100.0f);
  delay.setKnob(amp::Delay::feedback, 0.5f);
  delay.setKnob(amp::Delay::mix, 0.5f);
  switchOn(delay);
  std::vector<float> impulse(48000);
  impulse[0] = 1.0f;
  const auto output = through(delay, impulse);
  CHECK(std::abs(output[0] - 0.5f) < 1e-3f);
  CHECK(std::abs(output[4800] - 0.5f) < 1e-2f);
  CHECK(std::abs(output[9600] - 0.25f) < 1e-2f);
  CHECK(std::abs(output[2400]) < 1e-6f);
}

void bypassIsExactAndForgets() {
  amp::Delay delay;
  switchOn(delay);
  through(delay, sine(220.0, 0.8f, 48000));

  delay.setEnabled(false);
  through(delay, std::vector<float>(4800));
  const auto input = sine(330.0, 0.5f, 4800);
  CHECK(through(delay, input) == input);

  // Switched back on into silence, there must be no echo from before.
  delay.setEnabled(true);
  CHECK(peak(through(delay, std::vector<float>(48000))) == 0.0f);
}

// ---------------------------------------------------------------------------
// The whole board
// ---------------------------------------------------------------------------

void orderMatters() {
  // Filtering before the drive leaves its harmonics in, after it takes them out.
  const auto brightness = [](bool filterLast) {
    amp::Engine engine;
    engine.chain().at(1).setEnabled(true);  // drive
    engine.chain().at(2).setEnabled(true);  // filter
    engine.chain().at(2).setKnob(amp::Filter::cutoff, 300.0f);
    makeLive(engine);
    if (!filterLast) engine.chain().move(1, 2);
    const auto output = run(engine, sine(200.0, 0.5f, 96000));
    float steepest = 0.0f;
    for (std::size_t i = 48000; i < output.size(); i++) {
      steepest = std::max(steepest, std::abs(output[i] - output[i - 1]));
    }
    return steepest / peak(output, 48000);
  };
  CHECK(brightness(false) > 2.0f * brightness(true));
}

void movingDoesNotClick() {
  amp::Engine engine;
  engine.chain().at(1).setEnabled(true);
  engine.chain().at(2).setEnabled(true);
  makeLive(engine);
  const auto tone = sine(110.0, 0.3f, 24000);
  const auto steepest = [](const std::vector<float>& samples) {
    float result = 0.0f;
    for (std::size_t i = 1; i < samples.size(); i++) {
      result = std::max(result, std::abs(samples[i] - samples[i - 1]));
    }
    return result;
  };
  const auto before = run(engine, tone);
  engine.chain().move(1, 2);
  CHECK(engine.chain().at(1).name() == std::string_view("Filter"));
  const auto during = run(engine, tone);
  const auto after = run(engine, tone);
  CHECK(steepest(during) < 1.5f * std::max(steepest(before), steepest(after)));
  CHECK(peak(after) > 0.05f);  // and it does come back
}

void survivesAbuse() {
  amp::Engine engine;
  addAmp(engine);
  makeLive(engine);
  std::minstd_rand random(7);
  std::uniform_real_distribution<float> unit(0.0f, 1.0f);
  std::vector<float> block(64);
  bool finite = true;
  float loudest = 0.0f;
  for (int i = 0; i < 20000; i++) {
    amp::Pedal& pedal = engine.chain().at(random() % engine.chain().size());
    const std::size_t knob = random() % pedal.knobs().size();
    const amp::KnobSpec& spec = pedal.knobs()[knob];
    pedal.setKnob(knob, spec.min + unit(random) * (spec.max - spec.min));
    pedal.setEnabled(unit(random) < 0.8f);
    if (i % 50 == 0) engine.chain().move(random() % 6, random() % 6);

    for (float& x : block) x = 2.0f * unit(random) - 1.0f;
    if (i % 100 == 0) block[5] = std::numeric_limits<float>::infinity();
    if (i % 100 == 1) block[6] = -std::numeric_limits<float>::max();
    engine.process(block.data(), block.data(), block.size());
    for (const float y : block) {
      finite = finite && std::isfinite(y);
      loudest = std::max(loudest, std::abs(y));
    }
  }
  CHECK(finite);
  CHECK(loudest <= amp::Limiter::ceiling + 1e-6f);
  CHECK(loudest > 0.1f);
}

void isFastEnough() {
  amp::Engine engine;
  addAmp(engine);
  for (std::size_t i = 0; i < engine.chain().size(); i++) engine.chain().at(i).setEnabled(true);
  makeLive(engine);
  engine.setRetune(-1);
  const auto input = sine(110.0, 0.5f, 480000);
  const auto begin = std::chrono::steady_clock::now();
  run(engine, input);
  const std::chrono::duration<double> elapsed = std::chrono::steady_clock::now() - begin;
  const double load = elapsed.count() / (static_cast<double>(input.size()) / sampleRate);
  amp::println("  all pedals on: {:.2f}% of real time", 100.0 * load);
  CHECK(load < 0.25);
}

// ---------------------------------------------------------------------------
// Retuning
// ---------------------------------------------------------------------------

// In cents from what it should be: what one string sounds like, retuned, from a
// sixth of a second that ends `end` samples in.
double centsOff(int semitones, double played, std::size_t end) {
  amp::Engine engine;
  makeLive(engine);
  engine.setRetune(semitones);
  const auto output = run(engine, sine(played, 0.5f, end));
  amp::PitchDetector detector(sampleRate);
  const auto heard =
      detector.detect(std::span(output).last(detector.inputSize())).value_or(1.0);
  return 1200.0 * std::log2(heard / played) - 100.0 * semitones;
}

void retuneMovesThePitch() {
  for (const int semitones : {-1, -2, -5, -12, 1, 7, 12}) {
    for (const double played : {82.41, 196.0, 329.63}) {
      // At different places between the jumps.
      for (const std::size_t end : {24000, 31111, 40000}) {
        const double off = centsOff(semitones, played, end);
        if (std::abs(off) >= 2.0) {
          amp::println("    {:+} from {} Hz: {:.1f} cents off", semitones, played, off);
        }
        CHECK(std::abs(off) < 2.0);
      }
    }
  }
}

// A steady note stays steady: the jumps are not heard as dips or clicks.
void retuneJumpsSmoothly() {
  for (const int semitones : {-1, -3, -7, -12, 2, 12}) {
    for (const double played : {82.41, 146.83, 440.0}) {
      amp::Engine engine;
      makeLive(engine);
      engine.setRetune(semitones);
      const auto output = run(engine, sine(played, 0.5f, 72000));
      // How loud, a whole number of waves at a time, and at least 20 ms.
      const double wave = sampleRate / (played * std::exp2(semitones / 12.0));
      const auto span = static_cast<std::size_t>(std::round(std::ceil(960.0 / wave) * wave));
      float quietest = 1.0f;
      float loudest = 0.0f;
      for (std::size_t from = 24000; from + span <= output.size(); from += span / 4) {
        double sum = 0.0;
        for (std::size_t i = from; i < from + span; i++) sum += output[i] * output[i];
        const auto rms = static_cast<float>(std::sqrt(sum / static_cast<double>(span)));
        quietest = std::min(quietest, rms);
        loudest = std::max(loudest, rms);
      }
      const float swing = amp::gainToDb(loudest / quietest);
      if (swing >= 0.5f) amp::println("    {:+} from {} Hz: {:.2f} dB", semitones, played, swing);
      CHECK(swing < 0.5f);
    }
  }
}

// What it costs: the time from a note to the first of it that comes out.
void retuneAddsLittleDelay() {
  for (const int semitones : {-1, -2, -5, -12, 2, 12}) {
    double longest = 0.0;
    // Notes that start at different places between the jumps.
    for (std::size_t silence = 4800; silence < 9600; silence += 331) {
      amp::Engine engine;
      makeLive(engine);
      engine.setRetune(semitones);
      run(engine, sine(220.0, 0.5f, 48000));
      std::vector<float> input(silence + 4800, 0.0f);
      const auto note = sine(196.0, 0.5f, 4800);
      std::copy(note.begin(), note.end(), input.begin() + static_cast<std::ptrdiff_t>(silence));
      const auto output = run(engine, input);
      // The first part of a sine is tiny: count from where it is well on its way.
      const auto first = [](const std::vector<float>& samples, std::size_t from) {
        for (std::size_t i = from; i < samples.size(); i++) {
          if (std::abs(samples[i]) > 0.2f) return i;
        }
        return samples.size();
      };
      // Long enough after the note before for its echo to be gone.
      const std::size_t lateBy = first(output, silence - 2400) - first(input, 0);
      longest = std::max(longest, static_cast<double>(lateBy) / sampleRate);
    }
    amp::println("    {:+}: at most {:.1f} ms", semitones, 1000.0 * longest);
    CHECK(longest < (std::abs(semitones) < 12 ? 0.025 : 0.040));
  }
}

void retuneOffIsExactAgain() {
  amp::Engine engine;
  makeLive(engine);
  engine.setRetune(-3);
  run(engine, sine(196.0, 0.5f, 48000));
  engine.setRetune(0);
  run(engine, sine(196.0, 0.5f, 4800));
  const auto input = sine(440.0, 0.8f, 4800);
  CHECK(run(engine, input) == input);
}

// Plays the probe through a pretend cable with the given delay and gain.
std::optional<amp::LatencyProbe::Result> probeThroughCable(std::size_t delay, float gain,
                                                           float noiseLevel,
                                                           std::size_t blockSize) {
  amp::LatencyProbe probe(sampleRate);
  std::minstd_rand random(1);
  std::normal_distribution<float> noise(0.0f, 1.0f);
  std::vector<float> cable(delay, 0.0f);  // samples still in flight
  std::vector<float> in(blockSize), out(blockSize);

  probe.start();
  while (!probe.done()) {
    for (std::size_t i = 0; i < blockSize; i++) {
      in[i] = gain * cable[i] + noiseLevel * noise(random);
    }
    probe.process(in.data(), out.data(), blockSize);
    cable.erase(cable.begin(), cable.begin() + static_cast<std::ptrdiff_t>(blockSize));
    cable.insert(cable.end(), out.begin(), out.end());
  }
  return probe.analyze();
}

void probeFindsTheDelay() {
  for (const std::size_t delay : {128, 333, 4801}) {
    const auto clean = probeThroughCable(delay, 1.0f, 0.0f, 64);
    CHECK(clean && clean->frames == delay);
    // Quiet, inverted and with noise at about a third of its level.
    const auto rough = probeThroughCable(delay, -0.1f, 0.005f, 128);
    CHECK(rough && rough->frames == delay);
  }
}

void probeReportsAMissingCable() {
  CHECK(!probeThroughCable(256, 0.0f, 0.0f, 64));
  CHECK(!probeThroughCable(256, 0.0f, 0.05f, 64));
}

}  // namespace

int main() {
  const auto test = [](const char* name, void (*body)()) {
    amp::println("{}", name);
    body();
  };
  test("starts muted", startsMuted);
  test("unity gain is bit exact", unityGainIsBitExact);
  test("gain is applied", gainIsApplied);
  test("mute fades and reaches zero", muteFadesAndReachesZero);
  test("limiter holds the ceiling", limiterHoldsTheCeiling);
  test("survives non-finite input", survivesNonFiniteInput);
  test("block size does not matter", blockSizeDoesNotMatter);
  test("processing never touches the heap", processingNeverTouchesTheHeap);
  test("knobs keep their units", knobsKeepTheirUnits);
  test("gate stops hum but not notes", gateStopsHumButNotNotes);
  test("drive compresses and respects its level", driveCompressesAndRespectsItsLevel);
  test("filter follows its curve", filterFollowsItsCurve);
  test("delay repeats on time", delayRepeatsOnTime);
  test("bypass is exact and forgets", bypassIsExactAndForgets);
  test("order matters", orderMatters);
  test("moving a pedal does not click", movingDoesNotClick);
  test("survives abuse", survivesAbuse);
  test("is fast enough", isFastEnough);
  test("retune moves the pitch", retuneMovesThePitch);
  test("retune jumps smoothly", retuneJumpsSmoothly);
  test("retune adds little delay", retuneAddsLittleDelay);
  test("retune off is exact again", retuneOffIsExactAgain);
  test("probe finds the delay", probeFindsTheDelay);
  test("probe reports a missing cable", probeReportsAMissingCable);

  if (failures) {
    amp::println("\n{} check(s) failed", failures);
    return EXIT_FAILURE;
  }
  amp::println("\nall passed");
  return EXIT_SUCCESS;
}
