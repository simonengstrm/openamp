#pragma once
#include "imgui.h"

namespace amp::theme {

inline constexpr ImVec4 warningText{0.88f, 0.42f, 0.46f, 1.0f};
inline constexpr ImVec4 heading{0.44f, 0.84f, 0.71f, 1.0f};
inline constexpr ImU32 accent = IM_COL32(112, 214, 181, 255);
inline constexpr ImU32 grip = IM_COL32(96, 112, 136, 255);

void apply();

}  // namespace amp::theme
