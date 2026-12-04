#pragma once
#include <atomic>
#include <cstddef>
#include <memory>
#include <vector>

#include "pedal.h"
#include "smoothed_value.h"

namespace amp {

// Pedals in series, which can be added, replaced, removed and reordered while
// playing.
//
// The control thread never touches the list the audio thread is using. It
// publishes a complete new one; the audio thread fades out, switches to it, fades
// back in, and hands the old list back to be freed, since freeing memory is not
// allowed on the audio thread either.
class PedalChain {
 public:
  using PedalPtr = std::shared_ptr<Pedal>;

  explicit PedalChain(std::vector<PedalPtr> pedals);
  ~PedalChain();
  PedalChain(const PedalChain&) = delete;
  PedalChain& operator=(const PedalChain&) = delete;

  // Control thread. Slot 0 is the first pedal the signal meets.
  std::size_t size() const { return pedals_.size(); }
  Pedal& at(std::size_t slot) { return *pedals_[slot]; }
  void swap(std::size_t slotA, std::size_t slotB);
  void add(PedalPtr pedal);
  // The new pedal takes over the slot, the switch and all knobs that still exist
  // by name.
  void replace(const Pedal& old, PedalPtr pedal);
  void remove(const Pedal& pedal);
  // Frees pedals the audio thread is done with. Call regularly: until it has
  // been, the next change has to wait.
  void collectGarbage();

  // While no audio is running.
  void prepare(double sampleRate);
  // Audio thread.
  void process(float* samples, std::size_t frames) noexcept;

 private:
  using Board = std::vector<PedalPtr>;

  void publish();

  Board pedals_;  // the control thread's view
  double sampleRate_ = 0.0;

  std::atomic<Board*> pending_{nullptr};  // control -> audio
  std::atomic<Board*> retired_{nullptr};  // audio -> control

  // Audio thread only.
  Board* active_;
  SmoothedValue fade_{1.0f};
};

}  // namespace amp
