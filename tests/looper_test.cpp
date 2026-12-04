// Records and plays loops offline, and takes them along to other presets.

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <numbers>
#include <vector>

#include "board/pedal_library.h"
#include "board/preset.h"
#include "board/preset_folder.h"
#include "board/session.h"
#include "engine/engine.h"
#include "engine/looper.h"
#include "text/print.h"

namespace {

using amp::Looper;
using State = amp::Looper::State;

constexpr double sampleRate = 48000.0;
int failures = 0;

#define CHECK(condition)                                          \
  do {                                                            \
    if (!(condition)) {                                           \
      amp::println("  FAILED line {}: {}", __LINE__, #condition); \
      failures++;                                                 \
    }                                                             \
  } while (false)

// A looper that is on, and the time that has passed on it. All times are whole blocks,
// because that is when a button is noticed.
struct Rig {
  static constexpr std::size_t block = 48;

  explicit Rig(double roundTrip = 0.0) : looper(roundTrip) {
    looper.prepare(sampleRate);
    looper.setEnabled(true);
    play(4800);
  }

  // Only what the loops add.
  std::vector<float> play(std::size_t frames, auto&& input) {
    std::vector<float> loops(frames);
    for (std::size_t i = 0; i < frames; i += block) {
      float samples[block];
      for (std::size_t j = 0; j < block; j++) samples[j] = input(i + j);
      looper.process(samples, block);
      for (std::size_t j = 0; j < block; j++) loops[i + j] = samples[j] - input(i + j);
    }
    return loops;
  }
  std::vector<float> play(std::size_t frames) {
    return play(frames, [](std::size_t) { return 0.0f; });
  }

  // A loop of the given length on the first track.
  void recordFirst(std::size_t frames, auto&& input) {
    looper.press(0);
    play(frames, input);
    looper.press(0);
  }

  Looper looper;
};

auto constant(float level) {
  return [level](std::size_t) { return level; };
}

auto clickAt(std::size_t frame) {
  return [frame](std::size_t i) { return i == frame ? 0.5f : 0.0f; };
}

bool isNear(float a, float b) { return std::abs(a - b) < 0.002f; }

// Where the clicks are.
std::vector<std::size_t> clicks(const std::vector<float>& samples) {
  std::vector<std::size_t> found;
  for (std::size_t i = 0; i < samples.size(); i++) {
    if (std::abs(samples[i]) > 0.2f) found.push_back(i);
  }
  return found;
}

void repeatsExactly() {
  Rig rig;
  CHECK(!rig.looper.hasRecording());
  rig.looper.press(0);
  const auto during = rig.play(24000, clickAt(9600));
  CHECK(clicks(during).empty());
  CHECK(rig.looper.state(0) == State::recording && rig.looper.loopSeconds() == 0.0);
  rig.looper.press(0);
  const auto after = rig.play(72000);
  CHECK(rig.looper.state(0) == State::playing && rig.looper.hasRecording());
  CHECK(std::abs(rig.looper.loopSeconds() - 0.5) < 1e-9);
  CHECK((clicks(after) == std::vector<std::size_t>{9600, 33600, 57600}));
}

// A steady tone that fits the loop goes on forever as if nothing had happened.
void hasNoSeam() {
  Rig rig;
  const auto tone = [](std::size_t i) {
    return 0.5f * static_cast<float>(std::sin(2.0 * std::numbers::pi * 100.0 *
                                              static_cast<double>(i) / sampleRate));
  };
  rig.looper.press(0);
  rig.play(24000, tone);
  rig.looper.press(0);
  rig.play(24000, tone);  // the end fades out over the start
  const auto loop = rig.play(48000);
  float worst = 0.0f;
  for (std::size_t i = 0; i < loop.size(); i++) worst = std::max(worst, std::abs(loop[i] - tone(i)));
  CHECK(worst < 0.002f);
}

void otherTracksGoRoundOnce() {
  Rig rig;
  rig.recordFirst(24000, constant(0.0f));
  rig.play(4800);
  // Starts in the middle, goes past the end, and stops by itself.
  rig.looper.press(1);
  rig.play(28800, constant(0.25f));
  CHECK(rig.looper.state(1) == State::playing);
  const auto loop = rig.play(48000);
  CHECK(std::ranges::all_of(loop, [](float y) { return std::abs(y - 0.25f) < 0.01f; }));
}

void endedEarlyTheRestIsSilent() {
  Rig rig;
  // Something old on the track, which must not come back.
  rig.recordFirst(24000, constant(0.0f));
  rig.looper.press(1);
  rig.play(28800, constant(0.4f));
  rig.looper.clear(1);
  rig.play(19200 + 4800);
  CHECK(rig.looper.state(1) == State::empty);

  // A third of a round, starting at a fifth of it.
  rig.looper.press(1);
  rig.play(9600, constant(0.25f));
  rig.looper.press(1);
  rig.play(24000 - 9600 - 4800);
  const auto loop = rig.play(24000);
  CHECK(isNear(loop[2400], 0.0f) && isNear(loop[12000], 0.25f) && isNear(loop[19200], 0.0f));
}

void overdubbingAdds() {
  Rig rig;
  rig.recordFirst(24000, constant(0.25f));
  rig.play(24000, constant(0.25f));
  rig.looper.press(0);
  rig.play(48000, constant(0.1f));
  CHECK(rig.looper.state(0) == State::overdubbing);
  rig.looper.press(0);
  rig.play(24000, constant(0.1f));
  const auto loop = rig.play(24000);
  CHECK(std::ranges::all_of(loop, [](float y) { return std::abs(y - 0.45f) < 0.01f; }));
}

void oneTrackRecordsAtATime() {
  Rig rig;
  rig.looper.press(0);
  rig.play(24000);
  rig.looper.press(2);
  rig.play(4800);
  CHECK(rig.looper.state(0) == State::playing && rig.looper.state(2) == State::recording);
  CHECK(std::abs(rig.looper.loopSeconds() - 0.5) < 1e-9);
  rig.looper.press(0);
  rig.play(48);
  CHECK(rig.looper.state(0) == State::overdubbing && rig.looper.state(2) == State::playing);
}

// The loop has a click. Someone plays another one exactly when they hear it, which
// arrives a round trip later. In the loop, both have to be at the same time.
void makesUpForLatency() {
  constexpr std::size_t roundTrip = 480;
  Rig rig(static_cast<double>(roundTrip) / sampleRate);
  rig.recordFirst(24000, clickAt(9600));
  for (const std::size_t track : {1u, 0u}) {  // a new track, and on top of the old one
    rig.looper.press(track);
    rig.play(24000, clickAt(9600 + roundTrip));
    if (track == 0) rig.looper.press(track);
    rig.play(24000);
    const auto loop = rig.play(24000);
    CHECK((clicks(loop) == std::vector<std::size_t>{9600}));
    CHECK(std::abs(loop[9600] - (track == 1 ? 1.0f : 1.5f)) < 0.01f);
  }
}

void mutingClearingAndLevels() {
  Rig rig;
  rig.recordFirst(24000, constant(0.2f));
  rig.looper.press(1);
  rig.play(24000, constant(0.1f));
  rig.play(24000);
  CHECK(isNear(rig.play(24000).back(), 0.3f));
  rig.looper.setKnob(0, 0.5f);
  CHECK(isNear(rig.play(24000).back(), 0.2f));
  rig.looper.setMuted(0, true);
  CHECK(isNear(rig.play(24000).back(), 0.1f));
  rig.looper.setMuted(0, false);

  // Nothing here may click.
  rig.looper.clear(1);
  const auto fading = rig.play(24000);
  for (std::size_t i = 1; i < fading.size(); i++) {
    if (std::abs(fading[i] - fading[i - 1]) > 0.003f) {
      CHECK(!"clicks");
      break;
    }
  }
  CHECK(isNear(fading.back(), 0.1f) && rig.looper.state(1) == State::empty);

  rig.looper.clearAll();
  CHECK(rig.play(24000).back() == 0.0f);
  CHECK(!rig.looper.hasRecording() && rig.looper.loopSeconds() == 0.0);
  rig.recordFirst(9600, constant(0.1f));  // and the next one sets a new length
  rig.play(48);
  CHECK(std::abs(rig.looper.loopSeconds() - 0.2) < 1e-9);
}

void stopsAndStartsFromTheBeginning() {
  Rig rig;
  rig.recordFirst(24000, clickAt(9600));
  rig.play(4800);
  rig.looper.setEnabled(false);
  CHECK(clicks(rig.play(48000)).empty());
  CHECK(rig.looper.state(0) == State::playing);
  rig.looper.press(0);  // starts it, and records nothing
  CHECK(clicks(rig.play(24000)) == std::vector<std::size_t>{9600});
  CHECK(rig.looper.state(0) == State::playing);

  // Clearing works while it is off.
  rig.looper.setEnabled(false);
  rig.play(9600);
  rig.looper.clearAll();
  rig.play(48);
  CHECK(!rig.looper.hasRecording());

  // Switching it off also ends the first recording, right then.
  rig.looper.press(3);
  rig.play(24000);
  CHECK(rig.looper.state(3) == State::recording);
  rig.looper.setEnabled(false);
  rig.play(48000);
  CHECK(std::abs(rig.looper.loopSeconds() - 0.5) < 1e-9);
}

void extremes() {
  Rig rig(0.5);  // a round trip longer than the loop
  rig.looper.press(0);
  rig.play(960);
  rig.looper.press(0);  // a double click
  rig.play(48);
  CHECK(!rig.looper.hasRecording() && rig.looper.loopSeconds() == 0.0);
  rig.recordFirst(4800, constant(0.1f));
  rig.looper.press(1);
  rig.play(9600, constant(0.1f));
  for (int i = 0; i < 400; i++) {  // like a child would
    if (i % 3 == 0) rig.looper.press(static_cast<std::size_t>(i * 7 % 4));
    if (i % 11 == 0) rig.looper.clear(static_cast<std::size_t>(i * 5 % 4));
    if (i % 17 == 0) rig.looper.setEnabled(!rig.looper.isEnabled());
    const auto loop = rig.play(static_cast<std::size_t>(i * 37 % 90) * 48, constant(0.01f));
    CHECK(std::ranges::all_of(loop, [](float y) { return std::abs(y) < 4.0f; }));
  }

  Rig full;
  full.looper.press(0);
  full.play(static_cast<std::size_t>(Looper::maxSeconds * sampleRate) + 4800);
  CHECK(full.looper.state(0) == State::playing);
  CHECK(std::abs(full.looper.loopSeconds() - Looper::maxSeconds) < 1e-9);
}

void survivesAnotherPreset() {
  amp::Engine engine;
  engine.prepare(sampleRate);
  const amp::script::ScriptFolder scripts("no such folder", engine.chain(), sampleRate);
  amp::CabinetFolder cabinets("no such folder");
  const amp::PedalLibrary library(scripts, cabinets);
  const auto run = [&](std::size_t frames) {
    std::vector<float> samples(frames, 0.1f);
    for (std::size_t i = 0; i + 64 <= frames; i += 64) {
      engine.process(samples.data() + i, samples.data() + i, 64);
      engine.chain().collectGarbage();
    }
  };
  const auto load = [&](const char* text) {
    CHECK(amp::apply(*amp::Preset::fromText(text), engine, library).empty());
    run(9600);
  };
  load("pedal on builtin:Amp\npedal on builtin:Looper\npedal on builtin:Delay");
  auto* looper = dynamic_cast<Looper*>(&engine.chain().at(1));
  CHECK(looper);
  if (!looper) return;

  // Without a recording, there is nothing to keep.
  load("pedal on builtin:Drive");
  CHECK(engine.chain().size() == 1);
  load("pedal on builtin:Amp\npedal on builtin:Looper\npedal on builtin:Delay");
  looper = dynamic_cast<Looper*>(&engine.chain().at(1));
  looper->press(0);
  run(24000);
  looper->press(0);
  run(6400);

  // It comes along, one from the end like before, and goes on playing.
  const double before = looper->positionSeconds();
  CHECK(amp::apply(*amp::Preset::fromText("pedal on builtin:Gate\npedal on builtin:Drive"), engine,
                   library)
            .empty());
  run(640);
  CHECK(engine.chain().size() == 3 && &engine.chain().at(1) == looper);
  CHECK(looper->state(0) == State::playing);
  CHECK(std::abs(looper->positionSeconds() - before - 640 / sampleRate) < 1e-9);

  // A preset with a looper of its own gets this one, where it wants it.
  load("pedal off builtin:Looper\n  level 1 0.5\npedal on builtin:Drive");
  CHECK(engine.chain().size() == 2 && &engine.chain().at(0) == looper);
  CHECK(looper->isEnabled() && looper->knob(0) == 1.0f && looper->state(0) == State::playing);

  load("");  // an empty board is meant to be empty
  CHECK(engine.chain().size() == 0);
}

}  // namespace

int main() {
  const auto test = [](const char* name, void (*body)()) {
    amp::println("{}", name);
    body();
  };
  test("repeats exactly", repeatsExactly);
  test("has no seam", hasNoSeam);
  test("other tracks go round once", otherTracksGoRoundOnce);
  test("ended early, the rest is silent", endedEarlyTheRestIsSilent);
  test("overdubbing adds", overdubbingAdds);
  test("one track records at a time", oneTrackRecordsAtATime);
  test("makes up for latency", makesUpForLatency);
  test("muting, clearing and levels", mutingClearingAndLevels);
  test("stops, and starts from the beginning", stopsAndStartsFromTheBeginning);
  test("extremes", extremes);
  test("survives another preset", survivesAnotherPreset);

  if (failures) {
    amp::println("\n{} check(s) failed", failures);
    return EXIT_FAILURE;
  }
  amp::println("\nall passed");
  return EXIT_SUCCESS;
}
