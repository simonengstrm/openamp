// The amp, the cabinets and reading cabinets from WAV files.

#include "engine/amp.h"

#include <algorithm>
#include <bit>
#include <chrono>
#include <cmath>
#include <complex>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <fstream>
#include <numbers>
#include <random>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "cabinet/cabinet_folder.h"
#include "cabinet/cabinet_models.h"
#include "cabinet/wav_file.h"
#include "engine/cabinet.h"
#include "engine/decibel.h"
#include "engine/oversampler.h"
#include "engine/pedals.h"
#include "text/print.h"

namespace {

constexpr double sampleRate = 48000.0;
int failures = 0;

#define CHECK(condition)                                          \
  do {                                                            \
    if (!(condition)) {                                           \
      amp::println("  FAILED line {}: {}", __LINE__, #condition); \
      failures++;                                                 \
    }                                                             \
  } while (false)

std::vector<float> sine(double frequency, float level, std::size_t frames,
                        double rate = sampleRate) {
  std::vector<float> samples(frames);
  for (std::size_t i = 0; i < frames; i++) {
    samples[i] = level * static_cast<float>(std::sin(2.0 * std::numbers::pi * frequency *
                                                     static_cast<double>(i) / rate));
  }
  return samples;
}

// Strings that were picked: overtones that fade, the high ones first.
std::vector<float> chord(std::initializer_list<double> notes, float level, std::size_t frames) {
  std::vector<float> samples(frames);
  for (std::size_t i = 0; i < frames; i++) {
    const double t = static_cast<double>(i) / sampleRate;
    double sum = 0.0;
    for (const double note : notes) {
      for (int n = 1; n <= 12; n++) {
        sum += std::exp(-t * (0.5 + 0.4 * n)) * std::sin(2.0 * std::numbers::pi * note * n * t) / n;
      }
    }
    samples[i] = static_cast<float>(sum);
  }
  float peak = 0.0f;
  for (const float x : samples) peak = std::max(peak, std::abs(x));
  for (float& x : samples) x *= level / peak;
  return samples;
}

std::vector<float> through(amp::Pedal& pedal, std::vector<float> samples) {
  pedal.process(samples.data(), samples.size());
  return samples;
}

void switchOn(amp::Pedal& pedal, double rate = sampleRate) {
  pedal.setEnabled(true);
  pedal.prepare(rate);
  through(pedal, std::vector<float>(48000));
}

float peak(const std::vector<float>& samples) {
  float result = 0.0f;
  for (const float x : samples) result = std::max(result, std::abs(x));
  return result;
}

float rmsDb(const std::vector<float>& samples) {
  double sum = 0.0;
  for (const float x : samples) sum += x * x;
  return amp::gainToDb(static_cast<float>(std::sqrt(sum / static_cast<double>(samples.size()))));
}

// How strong one frequency is. Exact if the samples hold whole periods of it.
double strength(std::span<const float> samples, double frequency, double rate = sampleRate) {
  const auto step = std::polar(1.0, -2.0 * std::numbers::pi * frequency / rate);
  std::complex<double> phase = 1.0, sum = 0.0;
  for (const float x : samples) {
    sum += phase * static_cast<double>(x);
    phase *= step;
  }
  return 2.0 * std::abs(sum) / static_cast<double>(samples.size());
}

double db(double gain) { return 20.0 * std::log10(std::max(gain, 1e-9)); }

// ---------------------------------------------------------------------------
// Oversampling and the amp
// ---------------------------------------------------------------------------

void oversamplingIsTransparent() {
  for (const double frequency : {50.0, 1000.0, 10000.0, 18000.0, 20000.0}) {
    amp::Oversampler oversampler;
    auto samples = sine(frequency, 0.5f, 24000);
    for (float& x : samples) x = oversampler.process(x, [](float y) { return y; });
    const double level = db(strength(std::span(samples).last(9600), frequency) / 0.5);
    CHECK(std::abs(level) < 0.1);
  }
}

void oversamplingHardlyDelays() {
  amp::Oversampler oversampler;
  double sum = 0.0, moment = 0.0;
  for (int i = 0; i < 4800; i++) {
    const double y = oversampler.process(i == 0 ? 1.0f : 0.0f, [](float x) { return x; });
    sum += y;
    moment += i * y;
  }
  const double ms = 1000.0 * moment / sum / sampleRate;
  amp::println("  {:.3f} ms", ms);
  CHECK(ms > 0.0 && ms < 0.2);
}

// The overtones of a distorted high note, against everything that isn't one.
double aliasingDb(amp::Pedal& pedal) {
  constexpr double note = 2485.0;
  const auto output = through(pedal, sine(note, 0.35f, 57600));
  const auto steady = std::span(output).last(9600);
  double wanted = 0.0, unwanted = 0.0;
  for (int bin = 10; bin < 3600; bin++) {  // 5 Hz each, up to 18 kHz
    const double power = std::pow(strength(steady, 5.0 * bin), 2);
    (bin % 497 == 0 ? wanted : unwanted) += power;
  }
  return 10.0 * std::log10(unwanted / wanted);
}

void highNotesStayClean() {
  const auto ampWith = [](float gain, float master) {
    amp::Amp amplifier;
    amplifier.setKnob(amp::Amp::gain, gain);
    amplifier.setKnob(amp::Amp::master, master);
    amplifier.setKnob(amp::Amp::treble, 10.0f);
    switchOn(amplifier);
    return aliasingDb(amplifier);
  };
  amp::Drive drive;
  drive.setKnob(amp::Drive::gain, 50.0f);
  drive.setKnob(amp::Drive::tone, 10000.0f);
  switchOn(drive);
  const double normal = ampWith(7.0f, 4.0f);
  const double extreme = ampWith(10.0f, 10.0f);
  const double driveAliasing = aliasingDb(drive);
  amp::println("  aliasing: amp {:.0f} dB, everything at full {:.0f} dB, drive {:.0f} dB", normal,
               extreme, driveAliasing);
  CHECK(normal < -55.0);
  CHECK(extreme < -40.0);
  CHECK(driveAliasing < -70.0);
}

void gainGoesFromCleanToDistorted() {
  const auto distortionDb = [](float gain, float level) {
    amp::Amp amplifier;
    amplifier.setKnob(amp::Amp::gain, gain);
    switchOn(amplifier);
    const auto output = through(amplifier, sine(200.0, level, 96000));
    const auto steady = std::span(output).last(9600);
    double overtones = 0.0;
    for (int n = 2; n < 60; n++) overtones += std::pow(strength(steady, 200.0 * n), 2);
    return 10.0 * std::log10(overtones) - db(strength(steady, 200.0));
  };
  double before = -200.0;
  for (const float gain : {0.0f, 2.0f, 4.0f, 6.0f, 8.0f, 10.0f}) {
    const double loud = distortionDb(gain, 0.3f);
    amp::println("  gain {:>2.0f}: overtones {:>6.1f} dB played hard, {:>6.1f} dB softly", gain,
                 loud, distortionDb(gain, 0.03f));
    CHECK(loud > before - 3.0);
    before = loud;
  }
  CHECK(distortionDb(0.0f, 0.1f) < -25.0);
  CHECK(distortionDb(10.0f, 0.1f) > -12.0);
}

void loudnessStaysInReach() {
  float quietest = 100.0f, loudest = -100.0f;
  for (const float gain : {0.0f, 2.0f, 4.0f, 6.0f, 8.0f, 10.0f}) {
    amp::Amp amplifier;
    amplifier.setKnob(amp::Amp::gain, gain);
    switchOn(amplifier);
    const auto output = through(amplifier, chord({110.0, 164.8, 220.0}, 0.35f, 96000));
    amp::println("  gain {:>2.0f}: {:.1f} dB rms, {:.1f} dB peak", gain, rmsDb(output),
                 amp::gainToDb(peak(output)));
    quietest = std::min(quietest, rmsDb(output));
    loudest = std::max(loudest, rmsDb(output));
    CHECK(peak(output) < 0.5f);
  }
  CHECK(loudest - quietest < 15.0f);
}

void toneControlsFollowTheCircuit() {
  const auto response = [](float bass, float mid, float treble, double frequency) {
    amp::Amp amplifier;
    amplifier.setKnob(amp::Amp::gain, 0.0f);
    amplifier.setKnob(amp::Amp::master, 0.0f);
    amplifier.setKnob(amp::Amp::presence, 0.0f);
    amplifier.setKnob(amp::Amp::bass, bass);
    amplifier.setKnob(amp::Amp::mid, mid);
    amplifier.setKnob(amp::Amp::treble, treble);
    switchOn(amplifier);
    const auto output = through(amplifier, sine(frequency, 0.001f, 57600));
    return db(strength(std::span(output).last(9600), frequency));
  };
  // Relative to all in the middle, which leaves nothing but the circuit.
  const auto difference = [&](float bass, float mid, float treble, double frequency) {
    return response(bass, mid, treble, frequency) - response(5, 5, 5, frequency);
  };
  CHECK(difference(0, 5, 5, 80) < -4.0);
  CHECK(std::abs(difference(0, 5, 5, 3000)) < 0.5);
  CHECK(difference(5, 5, 0, 5000) < -6.0);
  CHECK(difference(5, 5, 10, 5000) > 2.0);
  CHECK(std::abs(difference(5, 5, 10, 80)) < 0.5);
  // Solving the circuit's node equations gives 8.0 dB between the ends of the middle
  // knob at 700 Hz.
  CHECK(std::abs(response(5, 10, 5, 700) - response(5, 0, 5, 700) - 8.0) < 0.6);
}

// ---------------------------------------------------------------------------
// Cabinets
// ---------------------------------------------------------------------------

double responseDb(const std::vector<float>& taps, double frequency, double rate = sampleRate) {
  return db(0.5 * static_cast<double>(taps.size()) * strength(taps, frequency, rate));
}

void playsTheResponseExactly() {
  std::minstd_rand random(3);
  std::uniform_real_distribution<float> noise(-1.0f, 1.0f);
  amp::ImpulseResponse response{sampleRate, std::vector<float>(700)};
  for (float& x : response.samples) x = noise(random);
  const auto taps = amp::fit(response, sampleRate);
  CHECK(taps.size() == 700);

  amp::Cabinet cabinet("ir:noise", "noise", response);
  switchOn(cabinet);
  std::vector<float> input(3000);
  for (float& x : input) x = noise(random);
  const auto output = through(cabinet, input);
  // The cuts are still there when wide open, so compare what they can't reach:
  // the same sum, put through the same filters.
  amp::Cabinet plain("ir:click", "click", {sampleRate, {1.0f}});
  switchOn(plain);
  std::vector<float> expected(input.size());
  for (std::size_t n = 0; n < input.size(); n++) {
    for (std::size_t k = 0; k < std::min(taps.size(), n + 1); k++) {
      expected[n] += input[n - k] * taps[k];
    }
  }
  expected = through(plain, expected);
  float difference = 0.0f;
  for (std::size_t n = 0; n < input.size(); n++) {
    difference = std::max(difference, std::abs(output[n] - expected[n]));
  }
  CHECK(difference < 1e-3f * peak(expected));
}

void cabinetsSoundLikeCabinets() {
  for (const amp::CabinetModel& model : amp::cabinetModels()) {
    const auto taps = amp::fit(model.response, sampleRate);
    std::string line;
    for (const double f : {40.0, 80.0, 120.0, 200.0, 400.0, 800.0, 1600.0, 2500.0, 3500.0, 5000.0,
                           7000.0, 10000.0}) {
      line += std::format(" {:>4.0f}", responseDb(taps, f));
    }
    amp::println("  {:<12} {} ({} taps)", model.name, line, taps.size());
    CHECK(responseDb(taps, 10000.0) < responseDb(taps, 1000.0) - 24.0);
    CHECK(responseDb(taps, 40.0) < responseDb(taps, 120.0) - 8.0);
    CHECK(responseDb(taps, 2500.0) > responseDb(taps, 500.0));
    // No silence in front, so no latency.
    CHECK(std::ranges::any_of(std::span(taps).first(24),
                              [&](float x) { return std::abs(x) > 0.02f * peak(taps); }));
  }
}

void fitsAnySampleRate() {
  for (const amp::CabinetModel& model : amp::cabinetModels()) {
    const auto reference = amp::fit(model.response, 96000.0);
    for (const double rate : {44100.0, 48000.0, 88200.0, 192000.0}) {
      const auto taps = amp::fit(model.response, rate);
      CHECK(taps.size() <= 4096);
      for (const double f : {150.0, 400.0, 1000.0, 2500.0, 5000.0}) {
        CHECK(std::abs(responseDb(taps, f, rate) - responseDb(reference, f, 96000.0)) < 0.5);
      }
    }
  }
}

void evensOutRecordings() {
  // The same response, recorded quietly, from a distance and with a long tail of
  // nothing.
  const amp::ImpulseResponse& good = amp::cabinetModels()[0].response;
  amp::ImpulseResponse sloppy{good.sampleRate, std::vector<float>(5000)};
  for (const float x : good.samples) sloppy.samples.push_back(-0.003f * x);
  sloppy.samples.resize(400000);
  const auto a = amp::fit(good, sampleRate);
  const auto b = amp::fit(sloppy, sampleRate);
  CHECK(b.size() <= 4096);
  for (const double f : {100.0, 1000.0, 3000.0}) {
    CHECK(std::abs(responseDb(a, f) - responseDb(b, f)) < 0.2);
  }
  CHECK(amp::fit({sampleRate, {}}, sampleRate).empty());
  CHECK(amp::fit({sampleRate, std::vector<float>(100)}, sampleRate).empty());
  // Neither may crash.
  amp::Cabinet nothing("ir:nothing", "nothing", {sampleRate, {}});
  switchOn(nothing);
  CHECK(peak(through(nothing, sine(440.0, 0.5f, 4800))) == 0.0f);
}

// ---------------------------------------------------------------------------
// Files
// ---------------------------------------------------------------------------

void append(std::string& bytes, std::uint64_t value, int size) {
  for (int i = 0; i < size; i++) bytes += static_cast<char>(value >> (8 * i) & 0xFF);
}

struct Kind {
  unsigned format;
  unsigned bits;
  bool extensible = false;
};

std::string wavBytes(const std::vector<float>& samples, Kind kind, unsigned channels,
                     unsigned rate) {
  std::string data;
  for (const float x : samples) {
    for (unsigned channel = 0; channel < channels; channel++) {
      const double y = channel == 0 ? x : 0.1;  // the others must be ignored
      if (kind.format == 3) {
        append(data,
               kind.bits == 32 ? std::bit_cast<std::uint32_t>(static_cast<float>(y))
                               : std::bit_cast<std::uint64_t>(y),
               static_cast<int>(kind.bits / 8));
      } else if (kind.bits == 8) {
        append(data, static_cast<std::uint64_t>(std::lround(y * 127.0) + 128), 1);
      } else {
        const auto scaled = std::llround(y * (std::pow(2.0, kind.bits - 1) - 1.0));
        append(data, static_cast<std::uint64_t>(scaled), static_cast<int>(kind.bits / 8));
      }
    }
  }
  std::string format;
  append(format, kind.extensible ? 0xFFFE : kind.format, 2);
  append(format, channels, 2);
  append(format, rate, 4);
  append(format, rate * channels * kind.bits / 8, 4);
  append(format, channels * kind.bits / 8, 2);
  append(format, kind.bits, 2);
  if (kind.extensible) {
    append(format, 22, 2);
    append(format, kind.bits, 2);
    append(format, 0, 4);
    append(format, kind.format, 2);
    format.resize(40);
  }

  std::string chunks = "WAVE";
  chunks += "LIST";  // something to skip, of odd length
  append(chunks, 3, 4);
  chunks += std::string("abc\0", 4);
  chunks += "fmt ";
  append(chunks, format.size(), 4);
  chunks += format + "data";
  append(chunks, data.size(), 4);
  chunks += data;
  std::string file = "RIFF";
  append(file, chunks.size(), 4);
  return file + chunks;
}

void write(const std::filesystem::path& path, const std::string& bytes) {
  std::filesystem::create_directories(path.parent_path());
  std::ofstream(path, std::ios::binary) << bytes;
}

std::filesystem::path emptyFolder() {
  const auto folder = std::filesystem::temp_directory_path() / "amp_amp_test";
  std::filesystem::remove_all(folder);
  std::filesystem::create_directories(folder);
  return folder;
}

void readsEveryKindOfWav() {
  const auto file = emptyFolder() / "a.wav";
  const auto samples = sine(1000.0, 0.9f, 480);
  for (const Kind kind : {Kind{1, 8}, Kind{1, 16}, Kind{1, 24}, Kind{1, 32}, Kind{3, 32},
                          Kind{3, 64}, Kind{1, 24, true}, Kind{3, 32, true}}) {
    for (const unsigned channels : {1u, 2u}) {
      write(file, wavBytes(samples, kind, channels, 44100));
      const auto wav = amp::readWavFile(file, 1.0);
      CHECK(wav && wav->sampleRate == 44100.0 && wav->samples.size() == samples.size());
      if (!wav) continue;
      float difference = 0.0f;
      for (std::size_t i = 0; i < samples.size(); i++) {
        difference = std::max(difference, std::abs(wav->samples[i] - samples[i]));
      }
      CHECK(difference < (kind.bits == 8 ? 0.02f : 1e-4f));
    }
  }
  write(file, wavBytes(samples, {1, 16}, 1, 4000));
  CHECK(!amp::readWavFile(file, 0.1));  // too long
  write(file, wavBytes(samples, {2, 4}, 1, 44100));
  CHECK(!amp::readWavFile(file, 1.0));
  CHECK(!amp::readWavFile(file.parent_path() / "nope.wav", 1.0));
}

void survivesDamagedFiles() {
  const auto file = emptyFolder() / "a.wav";
  const std::string good = wavBytes(sine(1000.0, 0.9f, 40), {1, 24, true}, 2, 48000);
  for (std::size_t size = 0; size < good.size(); size += 3) {
    write(file, good.substr(0, size));
    const auto wav = amp::readWavFile(file, 1.0);
    CHECK(!wav || wav->samples.size() < 40);
  }
  std::minstd_rand random(5);
  for (int i = 0; i < 1500; i++) {
    std::string bad = good;
    for (int n = 0; n < 3; n++) bad[random() % 100] = static_cast<char>(random());
    write(file, bad);
    const auto wav = amp::readWavFile(file, 1.0);
    if (wav) CHECK(std::ranges::all_of(wav->samples, [](float x) { return std::isfinite(x); }));
  }
}

void foldersOfCabinets() {
  const auto folder = emptyFolder();
  std::vector<float> click(200);
  click[3] = 0.5f;
  write(folder / "One.wav", wavBytes(click, {1, 24}, 1, 48000));
  write(folder / "Pack" / "Mic 2.WAV", wavBytes(click, {1, 16}, 2, 96000));
  write(folder / "Silent.wav", wavBytes(std::vector<float>(200), {1, 16}, 1, 48000));
  write(folder / "Broken.wav", "hello");
  write(folder / "readme.txt", "hello");

  amp::CabinetFolder cabinets(folder);
  CHECK((cabinets.names() == std::vector<std::string>{"Broken", "One", "Pack/Mic 2", "Silent"}));
  const auto cabinet = cabinets.create("ir:Pack/Mic 2", "Pack/Mic 2");
  CHECK(cabinet && cabinet->type() == "ir:Pack/Mic 2");
  CHECK(!cabinets.create("ir:nope", "nope") && !cabinets.create("ir:../One", "../One"));
  CHECK(cabinets.problems().empty());
  CHECK(!cabinets.create("ir:Broken", "Broken") && !cabinets.create("ir:Silent", "Silent"));
  CHECK(cabinets.problems().size() == 2);

  // Repaired or removed, it is no problem any more.
  write(folder / "Broken.wav", wavBytes(click, {1, 24}, 1, 48000));
  CHECK(cabinets.create("ir:Broken", "Broken"));
  std::filesystem::remove(folder / "Silent.wav");
  cabinets.refresh();
  CHECK(cabinets.problems().empty() && cabinets.names().size() == 3);
  CHECK(amp::CabinetFolder(folder / "nope").names().empty());
}

void isFastEnough() {
  const auto input = chord({110.0, 164.8, 220.0}, 0.35f, 240000);
  const auto measure = [&](const char* name, amp::Pedal& pedal, double rate) {
    switchOn(pedal, rate);
    const auto begin = std::chrono::steady_clock::now();
    through(pedal, input);
    const std::chrono::duration<double> elapsed = std::chrono::steady_clock::now() - begin;
    const double load = elapsed.count() * rate / static_cast<double>(input.size());
    amp::println("  {:<16} {:>6.0f} Hz: {:.2f}% of real time", name, rate, 100.0 * load);
    CHECK(load < (rate > 100000.0 ? 0.5 : 0.15));
  };
  amp::ImpulseResponse longest{sampleRate, std::vector<float>(20000)};
  std::minstd_rand random(3);
  for (float& x : longest.samples) x = static_cast<float>(random() % 1000) - 500.0f;
  for (const double rate : {48000.0, 192000.0}) {
    amp::Amp amplifier;
    measure("amp", amplifier, rate);
    amp::Cabinet cabinet("ir:longest", "longest", longest);
    measure("longest cabinet", cabinet, rate);
  }
}

}  // namespace

int main() {
  const auto test = [](const char* name, void (*body)()) {
    amp::println("{}", name);
    body();
  };
  test("oversampling is transparent", oversamplingIsTransparent);
  test("oversampling hardly delays", oversamplingHardlyDelays);
  test("high notes stay clean", highNotesStayClean);
  test("gain goes from clean to distorted", gainGoesFromCleanToDistorted);
  test("loudness stays in reach", loudnessStaysInReach);
  test("tone controls follow the circuit", toneControlsFollowTheCircuit);
  test("plays the response exactly", playsTheResponseExactly);
  test("cabinets sound like cabinets", cabinetsSoundLikeCabinets);
  test("fits any sample rate", fitsAnySampleRate);
  test("evens out recordings", evensOutRecordings);
  test("reads every kind of wav", readsEveryKindOfWav);
  test("survives damaged files", survivesDamagedFiles);
  test("folders of cabinets", foldersOfCabinets);
  test("is fast enough", isFastEnough);
  std::filesystem::remove_all(std::filesystem::temp_directory_path() / "amp_amp_test");

  if (failures) {
    amp::println("\n{} check(s) failed", failures);
    return EXIT_FAILURE;
  }
  amp::println("\nall passed");
  return EXIT_SUCCESS;
}
