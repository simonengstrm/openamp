#pragma once
#include <filesystem>
#include <string>

#include "gui/widgets.h"

namespace amp {

// What the user likes the window to be like, between runs of the app.
struct Settings {
  widgets::ControlStyle controls = widgets::ControlStyle::knobs;
  std::string tuning;  // by name; empty before the first choice
  int retune = 0;      // semitones up or down
};

// The defaults for whatever isn't in the file, or if there is none.
Settings loadSettings(const std::filesystem::path& file);
void saveSettings(const std::filesystem::path& file, const Settings& settings);

}  // namespace amp
