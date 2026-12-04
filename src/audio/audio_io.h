#pragma once
#include <array>
#include <atomic>
#include <cstddef>
#include <expected>
#include <functional>
#include <string>
#include <vector>

#include "portaudio.h"

namespace amp {

struct DeviceInfo {
  std::string name;
  std::string hostApi;
  int inputChannels;
  int outputChannels;
  double defaultSampleRate;
};

struct StreamConfig {
  // Case-insensitive substrings. Empty means the system default device, and for
  // the host API the lowest-latency one available.
  std::string inputHint;
  std::string outputHint;
  std::string hostApiHint;
  int inputChannel = -1;    // 0-based; -1 picks one, see AudioIO::open()
  double sampleRate = 0.0;  // 0 tries the devices' own rates first
  unsigned bufferFrames = 64;
  // WASAPI only: bypass the Windows mixer, which silences every other program.
  // Not the default because it has not been shown to help: PortAudio runs
  // exclusive full-duplex streams by polling, with large host buffers.
  bool exclusive = false;
};

// What open() actually got, which is not always what was asked for.
struct StreamDescription {
  std::string inputName;
  std::string outputName;
  std::string hostApi;
  int inputChannel;
  int inputChannelCount;
  double sampleRate;
  unsigned bufferFrames;
  bool exclusive;
  // As claimed by the driver. LatencyProbe measures the real figure.
  double reportedInputLatency;
  double reportedOutputLatency;
};

struct StreamStats {
  unsigned callbacks;
  unsigned inputDropouts;
  unsigned outputDropouts;
  double worstCallbackMs;  // must stay below the duration of one buffer
  double load;             // recent share of the available time, 0..1
};

// Runs on the audio thread: must not allocate, lock or do I/O. Mono in and out.
using RenderCallback = std::function<void(const float* in, float* out, std::size_t frames)>;

// One full-duplex stream. Input and output share a single callback, so a block
// leaves in the same callback it arrived in and no queue sits in between.
class AudioIO {
 public:
  AudioIO();
  ~AudioIO();
  AudioIO(const AudioIO&) = delete;
  AudioIO& operator=(const AudioIO&) = delete;

  std::vector<DeviceInfo> listDevices() const;

  // Split from start() so the caller can prepare its processing for the sample
  // rate that was actually obtained.
  std::expected<StreamDescription, std::string> open(const StreamConfig& config);
  std::expected<void, std::string> start(RenderCallback render);
  void close();

  bool isActive() const;
  StreamStats stats() const;
  void resetStats();

 private:
  static constexpr std::size_t maxBlock = 1024;

  static int streamCallback(const void* input, void* output, unsigned long frames,
                            const PaStreamCallbackTimeInfo* timeInfo,
                            PaStreamCallbackFlags statusFlags, void* userData);

  PaError initError_ = paNoError;
  PaStream* stream_ = nullptr;
  RenderCallback render_;

  int inputChannelCount_ = 0;
  int outputChannelCount_ = 0;
  int inputChannel_ = 0;
  // Mono scratch, owned here so the callback never allocates.
  std::array<float, maxBlock> monoIn_{};
  std::array<float, maxBlock> monoOut_{};

  std::atomic<unsigned> callbacks_{0};
  std::atomic<unsigned> inputDropouts_{0};
  std::atomic<unsigned> outputDropouts_{0};
  std::atomic<double> worstCallbackMs_{0.0};
};

}  // namespace amp
