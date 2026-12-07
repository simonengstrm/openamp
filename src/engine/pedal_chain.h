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
  const Pedal& at(std::size_t slot) const { return *pedals_[slot]; }
  // For putting it on the next board as well.
  PedalPtr share(std::size_t slot) const { return pedals_[slot]; }
  // Puts a pedal in front of the one in `slot`, or at the end if slot is size().
  void insert(std::size_t slot, PedalPtr pedal);
  // Takes a pedal out and puts it back so that it ends up in slot `to`.
  void move(std::size_t from, std::size_t to);
  // The new pedal takes over the slot, the switch and all knobs that still exist
  // by name.
  void replace(std::size_t slot, PedalPtr pedal);
  void remove(std::size_t slot);
  // A whole new board at once, with a single short fade. Pedals that are also on the
  // current one go on undisturbed.
  void set(std::vector<PedalPtr> pedals);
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
