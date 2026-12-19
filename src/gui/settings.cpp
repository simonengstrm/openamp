#include "settings.h"

#include <algorithm>
#include <charconv>
#include <format>
#include <sstream>

#include "board/preset_folder.h"
#include "engine/pitch_shifter.h"

namespace amp {

Settings loadSettings(const std::filesystem::path& file) {
  Settings settings;
  const auto text = readFile(file);
  std::istringstream lines(text.value_or(""));
  for (std::string line; std::getline(lines, line);) {
    if (line.ends_with('\r')) line.pop_back();
    if (line == "controls sliders") settings.controls = widgets::ControlStyle::sliders;
    if (line.starts_with("tuning ")) settings.tuning = line.substr(7);
    if (line.starts_with("retune ")) {
      int semitones = 0;
      const char* end = line.data() + line.size();
      if (std::from_chars(line.data() + 7, end, semitones).ptr == end) {
        settings.retune =
            std::clamp(semitones, -PitchShifter::maxSemitones, PitchShifter::maxSemitones);
      }
    }
  }
  return settings;
}

void saveSettings(const std::filesystem::path& file, const Settings& settings) {
  const bool isSliders = settings.controls == widgets::ControlStyle::sliders;
  std::string text = std::format("controls {}\n", isSliders ? "sliders" : "knobs");
  if (!settings.tuning.empty()) text += std::format("tuning {}\n", settings.tuning);
  if (settings.retune != 0) text += std::format("retune {}\n", settings.retune);
  // If it fails, the next run looks like the first one. Not worth a message.
  writeFile(file, text);
}

}  // namespace amp
