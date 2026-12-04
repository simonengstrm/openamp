#include "settings.h"

#include "board/preset_folder.h"

namespace amp {

Settings loadSettings(const std::filesystem::path& file) {
  Settings settings;
  const auto text = readFile(file);
  if (text && text->find("controls sliders") != std::string::npos) {
    settings.controls = widgets::ControlStyle::sliders;
  }
  return settings;
}

void saveSettings(const std::filesystem::path& file, const Settings& settings) {
  // If it fails, the next run looks like the first one. Not worth a message.
  writeFile(file, settings.controls == widgets::ControlStyle::sliders ? "controls sliders\n"
                                                                      : "controls knobs\n");
}

}  // namespace amp
