#pragma once
#include <cstddef>
#include <functional>
#include <optional>
#include <string>

#include "board/pedal_library.h"
#include "engine/pedal_chain.h"

namespace amp {

// What the user does to the board while it is being drawn. Done when the frame is
// finished, because drawing goes through the very list that this changes.
class BoardEdits {
 public:
  BoardEdits(PedalChain& chain, const PedalLibrary& library) : chain_(chain), library_(library) {}

  void add(const std::string& type, std::size_t slot);
  void move(std::size_t from, std::size_t to);
  void remove(std::size_t slot);
  // Puts the cabinet that is `step` further in the library into the slot, or the next
  // one in that direction that works.
  void stepCabinet(std::size_t slot, int step);
  void setCabinet(std::size_t slot, const std::string& type);

  void apply();

  // The slot of a pedal that was just added, once.
  std::optional<std::size_t> takeAdded();

 private:
  PedalChain& chain_;
  const PedalLibrary& library_;
  std::function<void()> pending_;
  std::optional<std::size_t> added_;
};

}  // namespace amp
