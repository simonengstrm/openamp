#pragma once
#include <cstddef>
#include <optional>
#include <span>
#include <vector>

namespace amp {

// Finds the pitch of a single string, from the lowest of a five-string bass to far up
// the neck of a guitar. Chords and noise have no pitch.
class PitchDetector {
 public:
  explicit PitchDetector(double sampleRate);

  // How many samples detect() wants: about a sixth of a second.
  std::size_t inputSize() const { return inputSize_; }

  // In Hz, or nothing if there is no clear note.
  std::optional<double> detect(std::span<const float> input);

 private:
  void reduce(std::span<const float> input);
  std::optional<double> findPeriod();
  double refine(double frequency) const;

  std::size_t step_;  // only every so many samples are looked at
  double rate_;       // of those
  std::size_t inputSize_;
  std::vector<float> lowPass_;
  std::vector<float> window_;
  std::vector<float> similarity_;  // to the same sound so many samples later
  std::vector<float> samples_;
};

}  // namespace amp
