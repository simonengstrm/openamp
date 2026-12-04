#pragma once
#include <expected>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "board/pedal_library.h"
#include "engine/engine.h"

namespace amp {

// Everything that makes up a sound: which pedals, in what order, how they are set,
// and the volume.
struct Preset {
  struct PedalState {
    std::string type;
    bool enabled = false;
    std::vector<std::pair<std::string, float>> knobs = {};  // by name, in their own unit
  };

  float volumeDb = 0.0f;
  std::vector<PedalState> pedals = {};

  // The text that is saved, which is meant to be readable:
  //
  //     volume -3
  //     pedal on builtin:Drive
  //       gain 30
  //
  std::string toText() const;
  static std::expected<Preset, std::string> fromText(std::string_view text);
};

// What is on the board right now.
Preset capture(Engine& engine);

// Puts a preset on the board. Returns the pedals that had to be left out because
// the library doesn't have them. A looper that holds a recording stays and goes on
// playing, whether the preset has one or not, unless the preset has no pedals at all.
std::vector<std::string> apply(const Preset& preset, Engine& engine, const PedalLibrary& library);

}  // namespace amp
