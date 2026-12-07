#pragma once
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include "engine/pedal_chain.h"

namespace amp {

// Where pedals usually go, for players who haven't put a board together before. Any
// order works and some odd ones sound great, so this only advises.

// What a pedal does and where it goes, in a sentence or two each.
struct PedalAdvice {
  std::string_view what;
  std::string_view where;
};

// For the pedals that come with the app. Null for the user's own.
const PedalAdvice* adviceFor(std::string_view type);

// Where a new pedal of this type usually goes among `types`, from the guitar on.
// After everything if it can't tell.
std::size_t usualSlot(const std::vector<std::string>& types, std::string_view type);

// What looks like a mistake about the order, as advice to show. Names are what the
// board calls the pedals, in the same order as their types.
std::vector<std::string> orderTips(const std::vector<std::string>& types,
                                   const std::vector<std::string>& names);

// The same for what is on a board.
std::size_t usualSlotOn(const PedalChain& chain, std::string_view type);
std::vector<std::string> orderTipsFor(const PedalChain& chain);

}  // namespace amp
