#include <raylib.h>

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cstdlib>
#include <expected>
#include <filesystem>
#include <format>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <vector>

#include "audio/audio_io.h"
#include "board/home_folder.h"
#include "board/pedal_library.h"
#include "board/preset_folder.h"
#include "board/session.h"
#include "cabinet/cabinet_folder.h"
#include "engine/engine.h"
#include "engine/latency_probe.h"
#include "gui/message_window.h"
#include "gui/pedalboard_window.h"
#include "script/script_folder.h"
#include "text/parse_number.h"
#include "text/print.h"

namespace {

using namespace std::chrono_literals;

constexpr std::string_view usage = R"(Usage: amp_playground [options]

  --list              list audio devices and exit
  --measure           measure round-trip latency (needs a loopback cable)

  --device <name>     use this device for both input and output
  --in <name>         input device
  --out <name>        output device
  --api <name>        audio API: asio, wasapi, directsound, mme, wdm on Windows,
                      alsa or jack on Linux, core audio on a Mac
  --channel <n>       input channel, counting from 1
                      (default: 2 if the device has it, else 1)
  --buffer <frames>   buffer size (default: 64)
  --rate <hz>         sample rate (default: the device's own)
  --pedals <folder>   where your .pedal files are (default: pedals)
  --cabinets <folder> where your cabinets are, as WAV files (default: cabinets)
  --presets <folder>  where presets are saved (default: presets)
                      The defaults are looked for here, then next to the app. The
                      Mac app keeps them in Music/Amp Playground.
  --exclusive         take sole control of the device (WASAPI only); other
                      programs go silent meanwhile
  --version           print the version and exit

Names are matched anywhere in the device name, ignoring case.
)";

struct Options {
  amp::StreamConfig stream;
  std::filesystem::path pedals = {};  // empty for the default, like the next two
  std::filesystem::path cabinets = {};
  std::filesystem::path presets = {};
  bool list = false;
  bool measure = false;
  bool help = false;
  bool version = false;
};

template <typename T>
std::optional<T> parseInteger(std::string_view text) {
  T value{};
  const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
  if (error != std::errc{} || end != text.data() + text.size()) return std::nullopt;
  return value;
}

std::expected<Options, std::string> parseOptions(int argc, char* argv[]) {
  Options options;
  const std::vector<std::string_view> args(argv + 1, argv + argc);

  for (std::size_t i = 0; i < args.size(); i++) {
    const std::string_view arg = args[i];
    if (arg == "--list") {
      options.list = true;
    } else if (arg == "--measure") {
      options.measure = true;
    } else if (arg == "--exclusive") {
      options.stream.exclusive = true;
    } else if (arg == "--version") {
      options.version = true;
    } else if (arg == "--help" || arg == "-h") {
      options.help = true;
    } else {
      // Everything else takes a value.
      const bool known = arg == "--device" || arg == "--in" || arg == "--out" || arg == "--api" ||
                         arg == "--channel" || arg == "--buffer" || arg == "--rate" ||
                         arg == "--pedals" || arg == "--cabinets" || arg == "--presets";
      if (!known) return std::unexpected(std::format("unknown option {}", arg));
      if (i + 1 == args.size()) return std::unexpected(std::format("{} needs a value", arg));
      const std::string_view value = args[++i];

      if (arg == "--device") {
        options.stream.inputHint = value;
        options.stream.outputHint = value;
      } else if (arg == "--in") {
        options.stream.inputHint = value;
      } else if (arg == "--out") {
        options.stream.outputHint = value;
      } else if (arg == "--pedals") {
        options.pedals = value;
      } else if (arg == "--cabinets") {
        options.cabinets = value;
      } else if (arg == "--presets") {
        options.presets = value;
      } else if (arg == "--api") {
        options.stream.hostApiHint = value;
      } else if (arg == "--channel") {
        const auto channel = parseInteger<int>(value);
        if (!channel || *channel < 1) return std::unexpected("--channel counts from 1");
        options.stream.inputChannel = *channel - 1;
      } else if (arg == "--buffer") {
        const auto frames = parseInteger<unsigned>(value);
        if (!frames || *frames < 16 || *frames > 4096) {
          return std::unexpected("--buffer must be 16 to 4096 frames");
        }
        options.stream.bufferFrames = *frames;
      } else {
        const auto rate = amp::parseNumber(value);
        if (!rate || *rate < 8000.0 || *rate > 192000.0) {
          return std::unexpected("--rate must be 8000 to 192000 Hz");
        }
        options.stream.sampleRate = *rate;
      }
    }
  }
  return options;
}

void fillInFolders(Options& options) {
#ifdef _WIN32
  const char* user = std::getenv("USERPROFILE");
#else
  const char* user = std::getenv("HOME");
#endif
  const std::filesystem::path home = amp::findHome(
      "", GetApplicationDirectory(), std::filesystem::path(user ? user : "") / "Music" / "Amp Playground");
  if (options.pedals.empty()) options.pedals = home / "pedals";
  if (options.cabinets.empty()) options.cabinets = home / "cabinets";
  if (options.presets.empty()) options.presets = home / "presets";
}

void printDevices(const amp::AudioIO& audio) {
  std::string hostApi;
  for (const amp::DeviceInfo& device : audio.listDevices()) {
    if (device.hostApi != hostApi) {
      hostApi = device.hostApi;
      amp::println("\n{}", hostApi);
    }
    amp::println("  {:>2} in {:>2} out  {:>6.0f} Hz  {}", device.inputChannels,
                 device.outputChannels, device.defaultSampleRate, device.name);
  }
}

void printStream(const amp::StreamDescription& stream) {
  amp::println("input:   {} (channel {} of {})", stream.inputName, stream.inputChannel + 1,
               stream.inputChannelCount);
  amp::println("output:  {}", stream.outputName);
  amp::println("stream:  {}{}, {:.0f} Hz, {} frames ({:.2f} ms)", stream.hostApi,
               stream.exclusive ? " exclusive" : "", stream.sampleRate, stream.bufferFrames,
               1000.0 * stream.bufferFrames / stream.sampleRate);
  amp::println("latency: {:.1f} ms in + {:.1f} ms out = {:.1f} ms, as reported by the driver",
               1000.0 * stream.reportedInputLatency, 1000.0 * stream.reportedOutputLatency,
               1000.0 * (stream.reportedInputLatency + stream.reportedOutputLatency));
}

int runPedalboard(amp::AudioIO& audio, const amp::StreamDescription& stream,
                  const Options& options) {
  amp::Engine engine;
  engine.prepare(stream.sampleRate);
  amp::script::ScriptFolder scripts(options.pedals, engine.chain(), stream.sampleRate);
  scripts.scan();
  if (!scripts.exists()) {
    amp::println("No folder \"{}\" here, so only the built-in pedals are available. Create it, or "
                 "choose another with --pedals.",
                 options.pedals.string());
  }

  // There from the start, as a place to drop files into.
  std::error_code ignored;
  std::filesystem::create_directories(options.cabinets, ignored);
  amp::CabinetFolder cabinets(options.cabinets);

  const amp::PedalLibrary library(scripts, cabinets,
                                  stream.reportedInputLatency + stream.reportedOutputLatency);
  amp::PresetFolder presets(options.presets);
  amp::Session session(engine, library, presets);
  session.restore();

  const auto started = audio.start([&engine](const float* in, float* out, std::size_t frames) {
    engine.process(in, out, frames);
  });
  if (!started) {
    amp::println(stderr, "Could not start audio: {}", started.error());
    return EXIT_FAILURE;
  }
  // Drivers report dropouts while a duplex stream spins up; those say nothing
  // about how it runs.
  std::this_thread::sleep_for(300ms);
  audio.resetStats();

  try {
    amp::PedalboardWindow window(engine, scripts, cabinets, library, presets, session, audio,
                                 stream);
    while (!window.shouldClose()) window.drawFrame();
  } catch (const std::runtime_error& error) {
    amp::println(stderr, "{}", error.what());
    audio.close();
    return EXIT_FAILURE;
  }

  session.store();

  // The callback refers to `engine`, which is about to go out of scope.
  audio.close();
  return EXIT_SUCCESS;
}

int runMeasurement(amp::AudioIO& audio, const amp::StreamDescription& stream) {
  constexpr int runs = 5;

  amp::println("\nConnect an output of the interface to input {} with a cable.",
               stream.inputChannel + 1);
  amp::println("Turn speakers and headphones down and direct monitoring off: this plays {} short "
               "bursts of noise.",
               runs);
  amp::println("Press Enter to start.");
  std::string line;
  if (!std::getline(std::cin, line)) return EXIT_FAILURE;

  amp::LatencyProbe probe(stream.sampleRate);
  const auto started = audio.start([&probe](const float* in, float* out, std::size_t frames) {
    probe.process(in, out, frames);
  });
  if (!started) {
    amp::println(stderr, "Could not start audio: {}", started.error());
    return EXIT_FAILURE;
  }
  std::this_thread::sleep_for(300ms);

  std::vector<std::size_t> latencies;
  for (int run = 1; run <= runs; run++) {
    probe.start();
    const auto deadline = std::chrono::steady_clock::now() + 5s;
    while (!probe.done() && std::chrono::steady_clock::now() < deadline) {
      std::this_thread::sleep_for(10ms);
    }
    if (!probe.done()) {
      amp::println(stderr, "The audio stream stopped delivering samples.");
      audio.close();
      return EXIT_FAILURE;
    }

    if (const auto result = probe.analyze()) {
      latencies.push_back(result->frames);
      amp::println("run {}: {} frames = {:.2f} ms (match {:.0f}%)", run, result->frames,
                   1000.0 * result->frames / stream.sampleRate, 100.0f * result->correlation);
    } else {
      amp::println("run {}: the burst did not come back", run);
    }
  }
  audio.close();

  if (latencies.empty()) {
    amp::println("\nNothing measured. Check the cable, the input gain and --channel.");
    return EXIT_FAILURE;
  }
  std::ranges::sort(latencies);
  amp::println("\nround trip: {:.2f} ms (median of {}, range {} to {} frames)",
               1000.0 * latencies[latencies.size() / 2] / stream.sampleRate, latencies.size(),
               latencies.front(), latencies.back());
  return EXIT_SUCCESS;
}

}  // namespace

int main(int argc, char* argv[]) {
  auto options = parseOptions(argc, argv);
  if (!options) {
    amp::println(stderr, "{}\n\n{}", options.error(), usage);
    return EXIT_FAILURE;
  }
  if (options->help) {
    amp::print("{}", usage);
    return EXIT_SUCCESS;
  }

  if (options->version) {
    amp::println("Amp Playground {}", AMP_VERSION);
    return EXIT_SUCCESS;
  }

  amp::AudioIO audio;
  if (options->list) {
    printDevices(audio);
    return EXIT_SUCCESS;
  }

  const auto stream = audio.open(options->stream);
  if (!stream) {
    amp::println(stderr, "Could not open audio: {}\nRun with --list to see the devices.",
                 stream.error());
    // Without options, it was probably double-clicked.
    if (argc == 1) {
      amp::showMessage("No sound",
                       std::format("The audio device can't be opened: {}.\n\nPlug in an audio "
                                   "interface and make it the default input and output, or choose "
                                   "one with --device. The README tells how.",
                                   stream.error()));
    }
    return EXIT_FAILURE;
  }
  printStream(*stream);

  fillInFolders(*options);
  return options->measure ? runMeasurement(audio, *stream)
                          : runPedalboard(audio, *stream, *options);
}
