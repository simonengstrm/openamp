#pragma once
#include <expected>
#include <filesystem>
#include <string>
#include <vector>

namespace amp {

struct WavFile {
  double sampleRate = 0.0;
  std::vector<float> samples = {};  // the first channel; full scale is 1
};

// PCM with 8 to 32 bits or floating point. Files longer than `maxSeconds` are
// refused. Errors are in words for the user.
std::expected<WavFile, std::string> readWavFile(const std::filesystem::path& path,
                                                double maxSeconds);

}  // namespace amp
