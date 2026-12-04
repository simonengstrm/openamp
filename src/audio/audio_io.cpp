#include "audio_io.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <string_view>

#ifdef _WIN32
#include "pa_win_wasapi.h"
#endif

namespace amp {

namespace {

bool containsIgnoringCase(std::string_view text, std::string_view part) {
  const auto equal = [](unsigned char a, unsigned char b) {
    return std::tolower(a) == std::tolower(b);
  };
  return !std::ranges::search(text, part, equal).empty() || part.empty();
}

std::string errorText(PaError error) {
  if (error == paUnanticipatedHostError) {
    const PaHostErrorInfo* host = Pa_GetLastHostErrorInfo();
    if (host && host->errorText && *host->errorText) return host->errorText;
  }
  return Pa_GetErrorText(error);
}

// WASAPI also lists every output as a recordable "loopback" input. Using one
// here would feed the output straight back into the effects.
bool isLoopback([[maybe_unused]] PaDeviceIndex device) {
#ifdef _WIN32
  return PaWasapi_IsLoopback(device) == 1;
#else
  return false;
#endif
}

// Host APIs to consider, best first. Only the named one if there is a hint.
std::vector<PaHostApiIndex> candidateHostApis(std::string_view hint) {
  if (!hint.empty()) {
    for (PaHostApiIndex i = 0; i < Pa_GetHostApiCount(); i++) {
      if (containsIgnoringCase(Pa_GetHostApiInfo(i)->name, hint)) return {i};
    }
    return {};
  }

  // PortAudio's default on Windows is MME, whose latency is unplayable.
  std::vector<PaHostApiIndex> candidates;
  for (const PaHostApiTypeId type : {paASIO, paWASAPI}) {
    const PaHostApiIndex i = Pa_HostApiTypeIdToHostApiIndex(type);
    if (i >= 0) candidates.push_back(i);
  }
  if (candidates.empty()) candidates.push_back(Pa_GetDefaultHostApi());
  return candidates;
}

// Stays within one host API: the same hardware appears once per API, and both
// halves of a duplex stream have to come from the same one.
PaDeviceIndex findDevice(PaHostApiIndex hostApi, std::string_view hint, bool input) {
  const PaHostApiInfo* api = Pa_GetHostApiInfo(hostApi);
  if (hint.empty()) return input ? api->defaultInputDevice : api->defaultOutputDevice;

  for (int i = 0; i < api->deviceCount; i++) {
    const PaDeviceIndex device = Pa_HostApiDeviceIndexToDeviceIndex(hostApi, i);
    const PaDeviceInfo* info = Pa_GetDeviceInfo(device);
    const int channels = input ? info->maxInputChannels : info->maxOutputChannels;
    if (channels > 0 && !isLoopback(device) && containsIgnoringCase(info->name, hint)) {
      return device;
    }
  }
  return paNoDevice;
}

std::vector<double> candidateSampleRates(double requested, double outputRate, double inputRate) {
  if (requested > 0.0) return {requested};
  std::vector<double> rates;
  for (const double rate : {outputRate, inputRate, 48000.0, 44100.0}) {
    if (std::ranges::find(rates, rate) == rates.end()) rates.push_back(rate);
  }
  return rates;
}

// The Windows mixer accepts any channel count, but exclusive mode only takes what
// the hardware has, and WASAPI doesn't tell: it lists a mono microphone as two
// channels. So start with two, then all of them, then one.
std::vector<int> candidateInputChannelCounts(int available, int requestedChannel) {
  std::vector<int> counts;
  for (const int count : {std::min(available, 2), available, 1}) {
    if (count > requestedChannel && std::ranges::find(counts, count) == counts.end()) {
      counts.push_back(count);
    }
  }
  return counts;
}

}  // namespace

AudioIO::AudioIO() : initError_(Pa_Initialize()) {}

AudioIO::~AudioIO() {
  close();
  if (initError_ == paNoError) Pa_Terminate();
}

std::vector<DeviceInfo> AudioIO::listDevices() const {
  std::vector<DeviceInfo> devices;
  if (initError_ != paNoError) return devices;
  for (PaDeviceIndex i = 0; i < Pa_GetDeviceCount(); i++) {
    if (isLoopback(i)) continue;
    const PaDeviceInfo* info = Pa_GetDeviceInfo(i);
    devices.push_back({.name = info->name,
                       .hostApi = Pa_GetHostApiInfo(info->hostApi)->name,
                       .inputChannels = info->maxInputChannels,
                       .outputChannels = info->maxOutputChannels,
                       .defaultSampleRate = info->defaultSampleRate});
  }
  return devices;
}

std::expected<StreamDescription, std::string> AudioIO::open(const StreamConfig& config) {
  close();
  if (initError_ != paNoError) return std::unexpected(errorText(initError_));

  const std::vector<PaHostApiIndex> hostApis = candidateHostApis(config.hostApiHint);
  if (hostApis.empty()) {
    return std::unexpected("no audio API matching \"" + config.hostApiHint + "\"");
  }

  // The best API that has both devices: a headset exists in WASAPI but not ASIO.
  const PaHostApiInfo* api = nullptr;
  PaDeviceIndex inputDevice = paNoDevice;
  PaDeviceIndex outputDevice = paNoDevice;
  std::string missing;
  for (const PaHostApiIndex hostApi : hostApis) {
    api = Pa_GetHostApiInfo(hostApi);
    // Exclusive mode only exists for WASAPI, so asking for it picks that API.
    if (config.exclusive && config.hostApiHint.empty() && api->type != paWASAPI) continue;
    inputDevice = findDevice(hostApi, config.inputHint, true);
    outputDevice = findDevice(hostApi, config.outputHint, false);
    if (inputDevice != paNoDevice && outputDevice != paNoDevice) break;

    const bool noInput = inputDevice == paNoDevice;
    if (!missing.empty()) missing += "; ";
    const std::string& hint = noInput ? config.inputHint : config.outputHint;
    missing += "no " + std::string(api->name) + (noInput ? " input" : " output") + " device";
    if (!hint.empty()) missing += " matching \"" + hint + "\"";
  }
  if (inputDevice == paNoDevice || outputDevice == paNoDevice) return std::unexpected(missing);
  const PaDeviceInfo* inputInfo = Pa_GetDeviceInfo(inputDevice);
  const PaDeviceInfo* outputInfo = Pa_GetDeviceInfo(outputDevice);

  if (config.inputChannel >= inputInfo->maxInputChannels) {
    return std::unexpected(std::string(inputInfo->name) + " has only " +
                           std::to_string(inputInfo->maxInputChannels) + " input channel(s)");
  }

  outputChannelCount_ = std::min(outputInfo->maxOutputChannels, 2);

  PaStreamParameters inputParameters{.device = inputDevice,
                                     .channelCount = 0,  // set per attempt below
                                     .sampleFormat = paFloat32,
                                     .suggestedLatency = 0.0,
                                     .hostApiSpecificStreamInfo = nullptr};
  PaStreamParameters outputParameters = inputParameters;
  outputParameters.device = outputDevice;
  outputParameters.channelCount = outputChannelCount_;

#ifdef _WIN32
  PaWasapiStreamInfo wasapi{};
  if (api->type == paWASAPI) {
    wasapi.size = sizeof(wasapi);
    wasapi.hostApiType = paWASAPI;
    wasapi.version = 1;
    wasapi.threadPriority = eThreadPriorityProAudio;
    wasapi.flags = paWinWasapiThreadPriority |
                   (config.exclusive ? paWinWasapiExclusive : paWinWasapiAutoConvert);
    inputParameters.hostApiSpecificStreamInfo = &wasapi;
    outputParameters.hostApiSpecificStreamInfo = &wasapi;
  }
#endif
  if (config.exclusive && api->type != paWASAPI) {
    return std::unexpected("exclusive mode only exists for WASAPI");
  }

  std::string errors;  // distinct ones: which attempt came closest isn't known
  for (const int channelCount :
       candidateInputChannelCounts(inputInfo->maxInputChannels, config.inputChannel)) {
    for (const double sampleRate : candidateSampleRates(
             config.sampleRate, outputInfo->defaultSampleRate, inputInfo->defaultSampleRate)) {
      inputParameters.channelCount = channelCount;
      inputParameters.suggestedLatency = config.bufferFrames / sampleRate;
      outputParameters.suggestedLatency = config.bufferFrames / sampleRate;
      // paClipOff: the engine's limiter already guarantees the range.
      const PaError error =
          Pa_OpenStream(&stream_, &inputParameters, &outputParameters, sampleRate,
                        config.bufferFrames, paClipOff, &AudioIO::streamCallback, this);
      if (error != paNoError) {
        stream_ = nullptr;
        const std::string text = errorText(error);
        if (!errors.contains(text)) errors += (errors.empty() ? "" : ", ") + text;
        continue;
      }

      inputChannelCount_ = channelCount;
      // On a Scarlett 2i2 the instrument input is channel 1 and the microphone
      // channel 0, so prefer channel 1 when it exists.
      inputChannel_ = config.inputChannel >= 0 ? config.inputChannel : (channelCount >= 2);

      const PaStreamInfo* info = Pa_GetStreamInfo(stream_);
      return StreamDescription{.inputName = inputInfo->name,
                               .outputName = outputInfo->name,
                               .hostApi = api->name,
                               .inputChannel = inputChannel_,
                               .inputChannelCount = inputChannelCount_,
                               .sampleRate = info->sampleRate,
                               .bufferFrames = config.bufferFrames,
                               .exclusive = config.exclusive,
                               .reportedInputLatency = info->inputLatency,
                               .reportedOutputLatency = info->outputLatency};
    }
  }
  return std::unexpected(errors);
}

std::expected<void, std::string> AudioIO::start(RenderCallback render) {
  if (!stream_) return std::unexpected("no open stream");
  render_ = std::move(render);
  resetStats();
  if (const PaError error = Pa_StartStream(stream_); error != paNoError) {
    return std::unexpected(errorText(error));
  }
  return {};
}

void AudioIO::close() {
  if (!stream_) return;
  Pa_StopStream(stream_);
  Pa_CloseStream(stream_);
  stream_ = nullptr;
}

bool AudioIO::isActive() const { return stream_ && Pa_IsStreamActive(stream_) == 1; }

StreamStats AudioIO::stats() const {
  return {.callbacks = callbacks_.load(std::memory_order_relaxed),
          .inputDropouts = inputDropouts_.load(std::memory_order_relaxed),
          .outputDropouts = outputDropouts_.load(std::memory_order_relaxed),
          .worstCallbackMs = worstCallbackMs_.load(std::memory_order_relaxed),
          .load = stream_ ? Pa_GetStreamCpuLoad(stream_) : 0.0};
}

void AudioIO::resetStats() {
  callbacks_.store(0, std::memory_order_relaxed);
  inputDropouts_.store(0, std::memory_order_relaxed);
  outputDropouts_.store(0, std::memory_order_relaxed);
  worstCallbackMs_.store(0.0, std::memory_order_relaxed);
}

int AudioIO::streamCallback(const void* input, void* output, unsigned long frames,
                            [[maybe_unused]] const PaStreamCallbackTimeInfo* timeInfo,
                            PaStreamCallbackFlags statusFlags, void* userData) {
  const auto begin = std::chrono::steady_clock::now();
  auto* self = static_cast<AudioIO*>(userData);
  const auto* in = static_cast<const float*>(input);
  auto* out = static_cast<float*>(output);
  const auto inputChannels = static_cast<std::size_t>(self->inputChannelCount_);
  const auto outputChannels = static_cast<std::size_t>(self->outputChannelCount_);
  const auto inputChannel = static_cast<std::size_t>(self->inputChannel_);

  for (std::size_t offset = 0; offset < frames; offset += maxBlock) {
    const std::size_t block = std::min<std::size_t>(frames - offset, maxBlock);
    for (std::size_t i = 0; i < block; i++) {
      // PortAudio passes null when the input dropped out.
      self->monoIn_[i] = in ? in[(offset + i) * inputChannels + inputChannel] : 0.0f;
    }
    self->render_(self->monoIn_.data(), self->monoOut_.data(), block);
    for (std::size_t i = 0; i < block; i++) {
      std::fill_n(out + (offset + i) * outputChannels, outputChannels, self->monoOut_[i]);
    }
  }

  self->callbacks_.fetch_add(1, std::memory_order_relaxed);
  if (statusFlags & (paInputUnderflow | paInputOverflow)) {
    self->inputDropouts_.fetch_add(1, std::memory_order_relaxed);
  }
  if (statusFlags & (paOutputUnderflow | paOutputOverflow)) {
    self->outputDropouts_.fetch_add(1, std::memory_order_relaxed);
  }
  const std::chrono::duration<double, std::milli> elapsed =
      std::chrono::steady_clock::now() - begin;
  if (elapsed.count() > self->worstCallbackMs_.load(std::memory_order_relaxed)) {
    self->worstCallbackMs_.store(elapsed.count(), std::memory_order_relaxed);
  }
  return paContinue;
}

}  // namespace amp
