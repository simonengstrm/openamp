#pragma once
#include <version>

#ifdef __cpp_lib_print
#include <print>
#else
#include <cstdio>
#include <format>
#include <string>
#include <utility>
#endif

namespace amp {

// std::print is the newest part of the standard library that we use, and not everywhere
// yet. It is worth having where it exists: it gets foreign letters right on Windows.
#ifdef __cpp_lib_print
using std::print;
using std::println;
#else
template <typename... Args>
void print(std::FILE* file, std::format_string<Args...> format, Args&&... args) {
  std::fputs(std::format(format, std::forward<Args>(args)...).c_str(), file);
}

template <typename... Args>
void print(std::format_string<Args...> format, Args&&... args) {
  print(stdout, format, std::forward<Args>(args)...);
}

template <typename... Args>
void println(std::FILE* file, std::format_string<Args...> format, Args&&... args) {
  std::fputs((std::format(format, std::forward<Args>(args)...) + '\n').c_str(), file);
}

template <typename... Args>
void println(std::format_string<Args...> format, Args&&... args) {
  println(stdout, format, std::forward<Args>(args)...);
}
#endif

}  // namespace amp
