// Plays synthetic strings to the tuner.

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <numbers>
#include <random>
#include <span>
#include <vector>

#include "engine/engine.h"
#include "tuner/level_check.h"
#include "tuner/tuner.h"
#include "text/print.h"

namespace {

int failures = 0;

#define CHECK(condition)                                             \
  do {                                                               \
    if (!(condition)) {                                              \
      amp::println("  FAILED line {}: {}", __LINE__, #condition);    \
      failures++;                                                    \
    }                                                                \
  } while (false)

struct Pluck {
  double cents = 0.0;  // away from the note
  double level = 0.1;
  double fundamental = 1.0;    // how strong the lowest partial is
  double stiffness = 0.00005;  // makes the higher partials sharp
  double noise = 0.0;
  double hum = 0.0;
};

std::vector<float> pluck(double note, const Pluck& how = {}, double rate = 48000.0) {
  constexpr double turn = 2.0 * std::numbers::pi;
  const double frequency = amp::frequencyOf(note + how.cents / 100.0);
  std::vector<float> samples(static_cast<std::size_t>(rate));
  std::mt19937 random(1);
  std::normal_distribution<double> normal;
  for (std::size_t i = 0; i < samples.size(); i++) {
    const double t = static_cast<double>(i) / rate;
    double x = how.noise * normal(random);
    for (const int k : {1, 2, 3}) x += how.hum / k * std::sin(turn * 50.0 * k * t);
    for (int k = 1; k <= 20 && k * frequency < 0.45 * rate; k++) {
      // The pitch is that of the lowest partial, stiffness included.
      const double sharp = std::sqrt((1.0 + how.stiffness * k * k) / (1.0 + how.stiffness));
      const double strength = (k == 1 ? how.fundamental : 1.0) / k;
      x += how.level * strength * std::exp(-0.5 * k * t) *
           std::sin(turn * frequency * k * sharp * t + 0.7 * k * k);
    }
    samples[i] = static_cast<float>(x);
  }
  return samples;
}

// How far off the detector is at most, in cents. A lot if it hears nothing.
double error(double note, const Pluck& how = {}, double rate = 48000.0) {
  amp::PitchDetector detector(rate);
  const std::vector<float> samples = pluck(note, how, rate);
  double worst = 0.0;
  for (std::size_t part = 3; part <= 9; part++) {
    const auto found = detector.detect(std::span(samples).first(samples.size() * part / 9));
    if (!found) return 9999.0;
    worst = std::max(worst, std::abs(100.0 * (amp::numberOf(*found) - note) - how.cents));
  }
  return worst;
}

// Plays to the tuner the way the window does.
void play(amp::Tuner& tuner, const std::vector<float>& samples, double& now) {
  constexpr std::size_t step = 1600;
  for (std::size_t end = tuner.inputSize(); end <= samples.size(); end += step) {
    tuner.listen(std::span(samples).subspan(end - tuner.inputSize(), tuner.inputSize()), now);
    now += step / 48000.0;
  }
}

void notesHaveTheRightPitch() {
  CHECK(amp::parseNote("A4").number == 69);
  CHECK(amp::parseNote("E2").number == 40);
  CHECK(amp::parseNote("Eb2").number == 39);
  CHECK(amp::parseNote("C#4").number == 61);
  CHECK(std::abs(amp::frequencyOf(40) - 82.41) < 0.01);
  CHECK(std::abs(amp::numberOf(440.0) - 69.0) < 1e-9);
  CHECK(amp::noteFromNumber(61).name == "C#" && amp::noteFromNumber(61).octave == 4);
  CHECK(amp::findTuning("Drop D").notes() == "D A D G B E");
  CHECK(amp::findTuning("no such thing").name == "Standard");
}

void everyStringOfEveryTuning() {
  double worst = 0.0;
  for (const amp::Tuning& tuning : amp::tunings()) {
    for (const amp::Note& note : tuning.strings) {
      for (const double cents : {-40.0, 0.0, 17.0}) {
        worst = std::max(worst, error(note.number, {.cents = cents}));
      }
    }
  }
  amp::println("  off by at most {:.2f} cents", worst);
  CHECK(worst < 1.0);
}

void difficultStrings() {
  const auto check = [](const char* what, const Pluck& how) {
    double worst = 0.0;
    for (const amp::Note& note : amp::findTuning("7-string drop A").strings) {
      worst = std::max(worst, error(note.number, how));
    }
    amp::println("  {}: off by at most {:.2f} cents", what, worst);
    CHECK(worst < 2.0);
  };
  check("weak lowest partial", {.fundamental = 0.15});
  check("stiff", {.stiffness = 0.0002});
  check("quiet", {.level = 0.003, .noise = 0.0001});
  check("noisy", {.noise = 0.005});
  check("with hum", {.hum = 0.001});
  for (const double rate : {44100.0, 96000.0, 192000.0}) CHECK(error(40.0, {}, rate) < 1.0);
  CHECK(amp::PitchDetector(192000.0).inputSize() <= amp::RecentSamples::maxCopy);
}

void onlyNotesHaveAPitch() {
  amp::PitchDetector detector(48000.0);
  CHECK(!detector.detect(std::vector<float>(48000)));
  CHECK(!detector.detect(std::vector<float>(48000, 0.2f)));
  CHECK(!detector.detect(std::vector<float>(100)));
  CHECK(!detector.detect(pluck(40.0, {.level = 0.0, .noise = 0.1})));
  std::vector<float> two = pluck(40.0);
  const std::vector<float> other = pluck(46.0);
  for (std::size_t i = 0; i < two.size(); i++) two[i] += other[i];
  CHECK(!detector.detect(two));
}

void picksTheClosestString() {
  amp::Tuner tuner(48000.0, amp::tunings().front());
  double now = 10.0;
  for (std::size_t i = 0; i < 6; i++) {
    play(tuner, pluck(tuner.tuning().strings[i].number, {.cents = -30.0}), now);
    CHECK(tuner.reading() && tuner.reading()->string == i);
    CHECK(tuner.reading() && std::abs(tuner.reading()->cents + 30.0) < 1.0);
    CHECK(!tuner.isDone(i));
  }
}

void aChosenStringStaysChosen() {
  // From standard to drop C, the low E is closer to the next string's G.
  amp::Tuner tuner(48000.0, amp::findTuning("Drop C"));
  double now = 10.0;
  play(tuner, pluck(40.0), now);
  CHECK(tuner.reading() && tuner.reading()->string == 1u);
  tuner.choose(0);
  CHECK(!tuner.reading());
  play(tuner, pluck(40.0), now);
  CHECK(tuner.reading() && tuner.reading()->string == 0u);
  CHECK(tuner.reading() && std::abs(tuner.reading()->cents - 400.0) < 1.0);
}

void remembersWhatIsDone() {
  amp::Tuner tuner(48000.0, amp::tunings().front());
  double now = 10.0;
  for (const amp::Note& note : tuner.tuning().strings) {
    CHECK(!tuner.isAllDone());
    play(tuner, pluck(note.number, {.cents = 1.0}), now);
  }
  CHECK(tuner.isAllDone());
  play(tuner, pluck(45.0, {.cents = 12.0}), now);  // it has slipped
  CHECK(!tuner.isDone(1) && tuner.isDone(0));
  tuner.setTuning(amp::findTuning("Drop D"));
  CHECK(!tuner.isDone(0));
}

void forgetsAfterAWhile() {
  amp::Tuner tuner(48000.0, amp::tunings().front());
  double now = 10.0;
  play(tuner, pluck(40.0), now);
  CHECK(tuner.reading() && tuner.reading()->isSounding);
  play(tuner, std::vector<float>(24000), now);
  CHECK(tuner.reading() && !tuner.reading()->isSounding);
  play(tuner, std::vector<float>(48000 * 3), now);
  CHECK(!tuner.reading());
}

void anyNote() {
  amp::Tuner tuner(48000.0, amp::findTuning("Any note"));
  double now = 10.0;
  play(tuner, pluck(61.0, {.cents = 20.0}), now);
  CHECK(tuner.reading() && tuner.reading()->target.name == "C#" && !tuner.reading()->string);
  CHECK(tuner.reading() && std::abs(tuner.reading()->cents - 20.0) < 1.0);
  CHECK(!tuner.isAllDone());
}

void hearsTheGuitarEvenWhenMuted() {
  amp::Engine engine;
  engine.prepare(48000.0);
  CHECK(engine.isMuted());
  const std::vector<float> samples = pluck(40.0);
  std::vector<float> output(64);
  for (std::size_t i = 0; i + 64 <= samples.size(); i += 64) {
    engine.process(samples.data() + i, output.data(), 64);
  }
  std::vector<float> latest(1000);
  engine.recentInput().copyLatest(latest);
  CHECK(std::ranges::equal(latest, std::span(samples).last(1000)));
}

// Plays to the level check the way the window does: what came in during the last tenth
// of a second, sixty times a second.
void play(amp::LevelCheck& check, const std::vector<float>& samples, double& now) {
  constexpr double rate = 48000.0;
  constexpr std::size_t frame = 800;
  constexpr std::size_t window = 4800;
  for (std::size_t end = frame; end <= samples.size(); end += frame) {
    const std::size_t begin = end > window ? end - window : 0;
    check.listen(std::span(samples).subspan(begin, end - begin), now);
    now += frame / rate;
  }
}

// What comes from a guitar nobody plays.
std::vector<float> hiss(double seconds, double level) {
  std::mt19937 random(2);
  std::normal_distribution<double> normal(0.0, level);
  std::vector<float> samples(static_cast<std::size_t>(48000.0 * seconds));
  for (float& x : samples) x = static_cast<float>(normal(random));
  return samples;
}

void levelCheckFindsTheGain() {
  const auto check = [](double peak) {
    amp::LevelCheck level;
    double now = 0.0;
    play(level, hiss(3.5, 0.0001), now);  // about -70 dB at its peaks
    CHECK(level.step() == amp::LevelCheck::Step::play && !level.wasDisturbed());
    CHECK(level.noiseDb() > -75.0f && level.noiseDb() < -65.0f);
    std::vector<float> strums;
    for (int i = 0; i < 4; i++) {
      std::vector<float> one = pluck(40.0 + 5 * i);
      const float top = std::ranges::max(one, {}, [](float x) { return std::abs(x); });
      for (float& x : one) x *= static_cast<float>(peak) / std::abs(top);
      strums.insert(strums.end(), one.begin(), one.end());
      strums.resize(strums.size() + 48000 / 2);
    }
    strums.resize(strums.size() + 48000);  // and lets the last one ring
    play(level, strums, now);
    CHECK(level.step() == amp::LevelCheck::Step::done);
    return level;
  };

  const amp::LevelCheck quiet = check(0.03);  // -30 dB
  amp::println("  peaks at {:.1f} dB, noise {:.1f} dB, turn up {:.1f} dB, gate {:.0f} dB",
               quiet.loudestDb(), quiet.noiseDb(), quiet.changeDb(), quiet.gateDb());
  CHECK(quiet.verdict() == amp::LevelCheck::Verdict::tooQuiet);
  CHECK(std::abs(quiet.changeDb() - 21.0f) < 0.5f);
  CHECK(std::abs(quiet.gateDb() - (quiet.noiseDb() + 21.0f + 6.0f)) < 1.0f);

  CHECK(check(0.35).verdict() == amp::LevelCheck::Verdict::good);  // -9 dB
  CHECK(std::abs(check(0.35).changeDb()) < 0.5f);
  CHECK(check(0.7).verdict() == amp::LevelCheck::Verdict::tooHot);  // -3 dB
  CHECK(check(1.0).verdict() == amp::LevelCheck::Verdict::tooHot);
  CHECK(check(1.0).changeDb() < -8.5f);
}

void levelCheckWaitsForQuiet() {
  amp::LevelCheck level;
  double now = 0.0;
  play(level, hiss(2.0, 0.0001), now);
  play(level, pluck(45.0), now);  // too soon
  CHECK(level.wasDisturbed() && level.step() == amp::LevelCheck::Step::quiet);
  play(level, hiss(3.5, 0.0001), now);
  CHECK(level.step() == amp::LevelCheck::Step::play);
  CHECK(level.noiseDb() < -60.0f);
}

void levelCheckNoticesNothing() {
  amp::LevelCheck level;
  double now = 0.0;
  play(level, hiss(10.0, 0.0001), now);
  CHECK(level.step() == amp::LevelCheck::Step::play && level.progress(now) == 0.0f);
  play(level, hiss(amp::LevelCheck::giveUpSeconds, 0.0001), now);
  CHECK(level.step() == amp::LevelCheck::Step::done);
  CHECK(level.verdict() == amp::LevelCheck::Verdict::nothing);
  level.start(now);
  CHECK(level.step() == amp::LevelCheck::Step::quiet && level.noiseDb() < -100.0f);
}

}  // namespace

int main() {
  const auto test = [](const char* name, void (*body)()) {
    amp::println("{}", name);
    body();
  };
  test("notes have the right pitch", notesHaveTheRightPitch);
  test("every string of every tuning", everyStringOfEveryTuning);
  test("difficult strings", difficultStrings);
  test("only notes have a pitch", onlyNotesHaveAPitch);
  test("picks the closest string", picksTheClosestString);
  test("a chosen string stays chosen", aChosenStringStaysChosen);
  test("remembers what is done", remembersWhatIsDone);
  test("forgets after a while", forgetsAfterAWhile);
  test("any note", anyNote);
  test("hears the guitar even when muted", hearsTheGuitarEvenWhenMuted);
  test("level check finds the gain", levelCheckFindsTheGain);
  test("level check waits for quiet", levelCheckWaitsForQuiet);
  test("level check notices nothing", levelCheckNoticesNothing);

  if (failures) {
    amp::println("\n{} check(s) failed", failures);
    return EXIT_FAILURE;
  }
  amp::println("\nall passed");
  return EXIT_SUCCESS;
}
