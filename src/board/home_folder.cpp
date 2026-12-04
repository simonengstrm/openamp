#include "home_folder.h"

#include <system_error>

namespace amp {

namespace fs = std::filesystem;

fs::path findHome(const fs::path& startedIn, const fs::path& appFolder,
                  const fs::path& userFolder) {
  std::error_code error;
  for (const fs::path& folder : {startedIn, appFolder}) {
    if (fs::is_directory(folder / "pedals", error)) return folder;
  }

  const fs::path examples = appFolder / ".." / "Resources";
  if (!fs::is_directory(examples / "pedals", error)) return startedIn;
  for (const char* name : {"pedals", "presets"}) {
    // Only once: what the user has deleted should stay deleted.
    if (fs::exists(userFolder / name, error)) continue;
    fs::create_directories(userFolder, error);
    fs::copy(examples / name, userFolder / name, fs::copy_options::recursive, error);
  }
  return userFolder;
}

}  // namespace amp
