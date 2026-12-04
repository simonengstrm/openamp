#pragma once
#include <string>

namespace amp {

// Tells why the app can't start, to someone who double-clicked it and sees no terminal.
// Returns when the window is closed.
void showMessage(const std::string& title, const std::string& text);

}  // namespace amp
