#pragma once
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "pedal.h"

namespace amp {

// Records what is played and repeats it, on four tracks that run in step. The first
// recording sets the length of the loop. One on another track can start anywhere, and
// ends by itself when it has gone round once.
//
// Switched off it stops, but keeps the recordings. Switched on it starts them from the
// beginning.
class Looper : public Pedal {
 public:
  static constexpr std::size_t trackCount = 4;
  static constexpr double maxSeconds = 60.0;

  enum class State { empty, recording, playing, overdubbing };

  // Whoever plays along to a loop hears it late, and is recorded late on top of that.
  // Knowing by how much, the looper puts the recording where it was meant to be.
  explicit Looper(double roundTripSeconds = 0.0);

  // The rest is for the control thread.

  // The one button of a track: records, then plays, then records on top, and so on.
  // Starts the looper if it is off.
  void press(std::size_t track);
  // With the last track goes the length of the loop.
  void clear(std::size_t track);
  void clearAll();
  void setMuted(std::size_t track, bool muted);
  bool isMuted(std::size_t track) const;

  State state(std::size_t track) const;
  // 0 until the first recording is done.
  double loopSeconds() const { return loopSeconds_.load(std::memory_order_relaxed); }
  // Since the start of the loop, or of the first recording.
  double positionSeconds() const { return positionSeconds_.load(std::memory_order_relaxed); }
  bool hasRecording() const override;

 protected:
  void onPrepare() override;
  void beginBlock() noexcept override;
  void reset() noexcept override;
  float tick(float x) noexcept override;

 private:
  struct Track {
    State state = State::empty;
    std::vector<float> samples;
    // What has been written since the track was empty; the rest is left over from
    // before. Goes round the end of the loop.
    std::size_t start = 0;
    std::size_t filled = 0;
    std::size_t shift = 0;      // how far behind the loop it is recorded
    SmoothedValue input{0.0f};  // fades a recording in and out, so that it doesn't click
    SmoothedValue level{0.0f};
    bool isClearing = false;  // while it fades out

    bool isRecording() const { return state == State::recording || state == State::overdubbing; }
  };

  void handlePress(Track& track) noexcept;
  void start(Track& track) noexcept;
  void stopRecording() noexcept;
  void finishFirst() noexcept;
  void empty(Track& track) noexcept;
  void record(Track& track, float x) noexcept;
  bool isWritten(const Track& track, std::size_t index) const noexcept;
  void publish() noexcept;

  double roundTripSeconds_;

  // Control -> audio: a bit per track to press, and then one per track to clear.
  std::atomic<std::uint32_t> commands_{0};
  std::array<std::atomic<bool>, trackCount> muted_{};

  // Audio -> control.
  std::array<std::atomic<State>, trackCount> states_{};
  std::atomic<double> loopSeconds_{0.0};
  std::atomic<double> positionSeconds_{0.0};

  // Audio thread only.
  std::array<Track, trackCount> tracks_;
  std::size_t length_ = 0;  // 0 until the first recording is done
  std::size_t position_ = 0;
  std::size_t latency_ = 0;
};

}  // namespace amp
