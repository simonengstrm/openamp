#pragma once
#include "engine/pedal.h"
#include "imgui.h"

namespace amp::widgets {

// How a value is set: by turning or by sliding.
enum class ControlStyle { knobs, sliders };

struct ControlColors {
  ImU32 text;
  ImU32 value;  // the part of the range below the current value
};

// What one control takes up, its name and value included.
ImVec2 controlSize(ControlStyle style);

// Draws a control at the cursor and changes `value` when it is used. Returns whether
// it did. Both styles have the same shortcuts: right-click goes back to the start,
// Ctrl+click or a double-click lets one type, and Shift makes dragging finer.
bool control(ControlStyle style, const KnobSpec& spec, float& value, ImVec2 size,
             const ControlColors& colors);

// The thing to step on. Returns whether someone did.
bool footswitch(const char* id, float radius);

void drawLed(ImVec2 center, float radius, bool isOn, ImU32 color);

// A round button with a cross that stays in the background until it is needed.
bool closeButton(const char* id, float size, ImU32 color);

// Two or more buttons in one, of which one is on. Returns the new choice.
int choice(const char* id, int current, std::initializer_list<const char*> names, ImVec2 size);

}  // namespace amp::widgets
