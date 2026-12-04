#pragma once
#include "engine/looper.h"
#include "gui/widgets.h"
#include "imgui.h"

namespace amp {

// How wide the inside of a looper is. It is as high as any other pedal.
inline constexpr float looperWidth = 400.0f;

// The four tracks next to each other, at a point on the screen.
void drawLooperTracks(Looper& looper, widgets::ControlStyle style, ImVec2 corner, float height,
                      const widgets::ControlColors& colors);

// What goes on either side of the footswitch: what the looper is doing, and the button
// that clears it.
void drawLooperFooter(Looper& looper, ImVec2 corner, ImVec2 size, ImU32 text);

// The keys 1 to 4 press the buttons, and 0 the footswitch. A guitarist has no hand for
// the mouse.
void handleLooperKeys(Looper& looper);

}  // namespace amp
