#pragma once
#include <cstddef>
#include <vector>

namespace amp {

// Moves everything up or down by whole semitones, so that a guitar in standard tuning
// sounds as if it were tuned to E flat, D and so on, chords included.
//
// It plays back what came in a moment ago, a little slower or faster than it came in.
// That changes the pitch, but the playing falls further and further behind the input
// (or catches up with it), so now and then it has to jump. It jumps to where the sound
// is most like where it is, a whole number of waves away, and fades over. At 0 it
// does nothing at all. Otherwise a note comes out up to 20 ms late a step or two down,
// up to 25 further down, and up to 15 going up.
class PitchShifter {
 public:
  static constexpr int maxSemitones = 12;

  // Allocates. Call before the first process(), while no audio is running.
  void prepare(double sampleRate);

  // In place. `semitones` may change from one call to the next: the change fades in.
  void process(float* samples, std::size_t frames, int semitones) noexcept;

 private:
  // Where the playing happens.
  struct Head {
    double delay = 0.0;  // how far behind the input, in samples
    double rate = 1.0;   // how fast it moves through the input: 1 is the pitch as played
  };
  // How far behind a head moving at a given rate may get, and how far it may jump.
  struct Limits {
    double lowest;
    double highest;
    std::size_t shortestJump;
    std::size_t longestJump;
  };

  Limits limitsFor(double rate) const;
  float at(std::size_t back) const { return history_[(newest_ - back) & mask_]; }
  float read(double delay) const;
  // How far to jump, towards newer input or older, so that the sound fits on.
  std::size_t bestJump(double delay, bool towardsNewer, std::size_t shortest,
                       std::size_t longest) const;
  float score(std::size_t from, std::size_t to, std::size_t step) const;
  void fadeTo(Head next);

  std::vector<float> history_;
  std::size_t mask_ = 0;
  std::size_t newest_ = 0;
  std::size_t window_ = 1;  // half of what is compared when looking for where to jump
  std::size_t searchLength_ = 1;
  std::size_t shortestJump_ = 1;
  std::size_t searchStep_ = 1;
  std::vector<float> fadeCurve_;  // from 0 to 1, one value per sample of a fade

  Head head_;
  Head next_;             // what the head is fading over to
  std::size_t fade_ = 0;  // how far into that fade; 0 when there is none
  float alike_ = 1.0f;    // how much the two sound alike there, from 0 to 1
};

}  // namespace amp
