#pragma once
#include <cmath>
#include <cstdlib>
#include <optional>
#include <string>
#include <string_view>

namespace amp {

// Reads "-1.5e3", if that is all there is in the text. (std::from_chars would do, but
// Apple's doesn't know decimals.)
inline std::optional<double> parseNumber(std::string_view text) {
  // strtod also takes spaces, "inf" and hexadecimal.
  if (text.empty() || text.front() == '+') return std::nullopt;
  if (text.find_first_not_of("0123456789+-.eE") != std::string_view::npos) return std::nullopt;
  const std::string copy(text);
  char* end = nullptr;
  const double value = std::strtod(copy.c_str(), &end);
  if (end != copy.c_str() + copy.size() || !std::isfinite(value)) return std::nullopt;
  return value;
}

}  // namespace amp
