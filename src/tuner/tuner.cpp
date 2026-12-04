#include "tuner.h"

#include <algorithm>
#include <cmath>

namespace amp {

namespace {

constexpr std::size_t maxRecent = 5;
constexpr double holdSeconds = 2.0;
constexpr double judgeSeconds = 0.4;
// Anything further away, in semitones, isn't that string.
constexpr double maxDistance = 5.5;
constexpr double maxDistanceIfChosen = 12.5;

}  // namespace

Tuner::Tuner(double sampleRate, const Tuning& tuning) : detector_(sampleRate) { setTuning(tuning); }

void Tuner::setTuning(const Tuning& tuning) {
  tuning_ = &tuning;
  isDone_.assign(tuning.strings.size(), false);
  choose(std::nullopt);
}

void Tuner::choose(std::optional<std::size_t> string) {
  chosen_ = string;
  forget();
}

bool Tuner::isAllDone() const {
  return !isDone_.empty() && std::ranges::all_of(isDone_, [](bool done) { return done; });
}

void Tuner::forget() {
  recent_.clear();
  reading_.reset();
  judgement_.reset();
}

void Tuner::listen(std::span<const float> samples, double now) {
  const std::optional<double> frequency = detector_.detect(samples);
  if (!frequency || !read(*frequency)) {
    recent_.clear();
    judgement_.reset();
    if (reading_) reading_->isSounding = false;
    if (now - lastHeard_ > holdSeconds) reading_.reset();
    return;
  }

  // The middle one of the last few, so that a single wrong one doesn't show.
  recent_.push_back(*frequency);
  if (recent_.size() > maxRecent) recent_.pop_front();
  if (recent_.size() < 3) return;
  std::vector<double> sorted(recent_.begin(), recent_.end());
  std::ranges::sort(sorted);

  const std::optional<Reading> before = reading_;
  reading_ = read(sorted[sorted.size() / 2]);
  lastHeard_ = now;
  if (before && before->string != reading_->string) judgement_.reset();
  judge(*reading_, now);
}

std::optional<Tuner::Reading> Tuner::read(double frequency) const {
  const double number = numberOf(frequency);
  Reading reading{.target = {}, .string = chosen_, .frequency = frequency, .isSounding = true};
  if (tuning_->strings.empty()) {
    reading.target = noteFromNumber(static_cast<int>(std::lround(number)));
  } else {
    const auto distance = [&](const Note& note) { return std::abs(number - note.number); };
    if (!chosen_) {
      const auto closest = std::ranges::min_element(tuning_->strings, {}, distance);
      reading.string = static_cast<std::size_t>(closest - tuning_->strings.begin());
    }
    reading.target = tuning_->strings[*reading.string];
    if (distance(reading.target) > (chosen_ ? maxDistanceIfChosen : maxDistance)) {
      return std::nullopt;
    }
  }
  reading.cents = 100.0 * (number - reading.target.number);
  return reading;
}

// While it is being tuned, a string passes the right pitch many times. It has to stay.
void Tuner::judge(const Reading& reading, double now) {
  if (!reading.string) return;
  if (judgement_ != reading.isInTune()) {
    judgement_ = reading.isInTune();
    judgedSince_ = now;
  }
  if (now - judgedSince_ >= judgeSeconds) isDone_[*reading.string] = *judgement_;
}

}  // namespace amp
