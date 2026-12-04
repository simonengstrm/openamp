#include "settings.h"

#include <format>
#include <sstream>

#include "board/preset_folder.h"

namespace amp {

Settings loadSettings(const std::filesystem::path& file) {
  Settings settings;
  const auto text = readFile(file);
  std::istringstream lines(text.value_or(""));
  for (std::string line; std::getline(lines, line);) {
    if (line.ends_with('\r')) line.pop_back();
    if (line == "controls sliders") settings.controls = widgets::ControlStyle::sliders;
    if (line.starts_with("tuning ")) settings.tuning = line.substr(7);
  }
  return settings;
}

void saveSettings(const std::filesystem::path& file, const Settings& settings) {
  const bool isSliders = settings.controls == widgets::ControlStyle::sliders;
  std::string text = std::format("controls {}\n", isSliders ? "sliders" : "knobs");
  if (!settings.tuning.empty()) text += std::format("tuning {}\n", settings.tuning);
  // If it fails, the next run looks like the first one. Not worth a message.
  writeFile(file, text);
}

}  // namespace amp
