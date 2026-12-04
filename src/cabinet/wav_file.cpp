#include "wav_file.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <fstream>
#include <iterator>
#include <optional>
#include <span>
#include <string_view>
#include <system_error>

namespace amp {

namespace {

constexpr std::uintmax_t maxFileSize = 64 * 1024 * 1024;

constexpr std::uint64_t pcm = 1;
constexpr std::uint64_t floatingPoint = 3;
constexpr std::uint64_t extensible = 0xFFFE;  // the real format comes later

using Bytes = std::span<const unsigned char>;

// Little-endian, as everything in the file. The caller makes sure it is there.
std::uint64_t number(Bytes bytes, std::size_t at, std::size_t size) {
  std::uint64_t value = 0;
  for (std::size_t i = 0; i < size; i++) value |= std::uint64_t{bytes[at + i]} << (8 * i);
  return value;
}

bool hasTag(Bytes bytes, std::size_t at, std::string_view tag) {
  return at + tag.size() <= bytes.size() &&
         std::equal(tag.begin(), tag.end(), bytes.begin() + static_cast<std::ptrdiff_t>(at));
}

struct Format {
  std::uint64_t kind = 0;
  std::size_t channels = 0;
  double sampleRate = 0.0;
  std::size_t frameSize = 0;
  std::size_t bits = 0;

  bool isSupported() const {
    const bool isPcm = kind == pcm && (bits == 8 || bits == 16 || bits == 24 || bits == 32);
    const bool isFloat = kind == floatingPoint && (bits == 32 || bits == 64);
    return (isPcm || isFloat) && channels > 0 && frameSize == channels * bits / 8 &&
           sampleRate >= 4000.0 && sampleRate <= 768000.0;
  }
};

std::optional<Format> readFormat(Bytes chunk) {
  if (chunk.size() < 16) return {};
  Format format{.kind = number(chunk, 0, 2),
                .channels = static_cast<std::size_t>(number(chunk, 2, 2)),
                .sampleRate = static_cast<double>(number(chunk, 4, 4)),
                .frameSize = static_cast<std::size_t>(number(chunk, 12, 2)),
                .bits = static_cast<std::size_t>(number(chunk, 14, 2))};
  if (format.kind == extensible && chunk.size() >= 26) format.kind = number(chunk, 24, 2);
  return format;
}

float readSample(Bytes data, std::size_t at, const Format& format) {
  const std::uint64_t raw = number(data, at, format.bits / 8);
  if (format.kind == floatingPoint) {
    return format.bits == 32 ? std::bit_cast<float>(static_cast<std::uint32_t>(raw))
                             : static_cast<float>(std::bit_cast<double>(raw));
  }
  if (format.bits == 8) return (static_cast<float>(raw) - 128.0f) / 128.0f;
  // Shifted all the way up, the sign is where an integer has it.
  const auto shifted = static_cast<std::uint32_t>(raw << (32 - format.bits));
  return static_cast<float>(static_cast<std::int32_t>(shifted) / 2147483648.0);
}

}  // namespace

std::expected<WavFile, std::string> readWavFile(const std::filesystem::path& path,
                                                double maxSeconds) {
  std::error_code error;
  const std::uintmax_t size = std::filesystem::file_size(path, error);
  if (error) return std::unexpected("the file can't be read");
  if (size > maxFileSize) return std::unexpected("the file is too large");
  std::ifstream stream(path, std::ios::binary);
  if (!stream) return std::unexpected("the file can't be read");
  const std::vector<unsigned char> file{std::istreambuf_iterator<char>(stream), {}};
  const Bytes bytes(file);
  if (!hasTag(bytes, 0, "RIFF") || !hasTag(bytes, 8, "WAVE")) {
    return std::unexpected("this is not a WAV file");
  }

  std::optional<Format> format;
  std::optional<Bytes> data;
  for (std::size_t at = 12; at + 8 <= bytes.size() && !data;) {
    // A program that was interrupted leaves sizes that are too large.
    const std::size_t length =
        std::min(static_cast<std::size_t>(number(bytes, at + 4, 4)), bytes.size() - at - 8);
    const Bytes chunk = bytes.subspan(at + 8, length);
    if (hasTag(bytes, at, "fmt ")) format = readFormat(chunk);
    if (hasTag(bytes, at, "data")) data = chunk;
    at += 8 + length + length % 2;
  }
  if (!format || !data) return std::unexpected("the WAV file is damaged");
  if (!format->isSupported()) {
    return std::unexpected("this kind of WAV file isn't supported; save it as 16 or 24 bit PCM");
  }

  WavFile wav{.sampleRate = format->sampleRate};
  const std::size_t frames = data->size() / format->frameSize;
  const double seconds = static_cast<double>(frames) / format->sampleRate;
  if (seconds > maxSeconds) {
    return std::unexpected(
        std::format("{:.0f} seconds of sound; an impulse response is a short click", seconds));
  }
  wav.samples.resize(frames);
  for (std::size_t i = 0; i < frames; i++) {
    wav.samples[i] = readSample(*data, i * format->frameSize, *format);
    if (!std::isfinite(wav.samples[i])) return std::unexpected("the WAV file is damaged");
  }
  return wav;
}

}  // namespace amp
