#pragma once
#include <filesystem>

namespace amp {

// Where the folders with pedals, presets and cabinets are, unless the user says
// otherwise: where the app was started, or else next to the app.
//
// A Mac app can't have them next to it, because macOS may run it from a read-only
// place. It carries examples inside, and they are copied to `userFolder` the first time.
std::filesystem::path findHome(const std::filesystem::path& startedIn,
                               const std::filesystem::path& appFolder,
                               const std::filesystem::path& userFolder);

}  // namespace amp
