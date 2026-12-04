#pragma once
#include <expected>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

#include "board/preset.h"

namespace amp {

// The saved presets: one *.preset file each, named after the preset.
class PresetFolder {
 public:
  explicit PresetFolder(std::filesystem::path folder);

  // As of the last refresh() or change made through this class.
  const std::vector<std::string>& names() const { return names_; }
  bool contains(const std::string& name) const;
  // Whether `from` can be renamed to `to`. Only changing upper and lower case is
  // fine, although that name exists already as far as Windows is concerned.
  bool canRename(const std::string& from, const std::string& to) const;
  void refresh();

  // All of these return what went wrong in words for the user.
  std::expected<Preset, std::string> load(const std::string& name) const;
  std::expected<void, std::string> save(const std::string& name, const Preset& preset);
  std::expected<void, std::string> remove(const std::string& name);
  std::expected<void, std::string> rename(const std::string& from, const std::string& to);

  // Empty if a preset can have this name, otherwise why not.
  static std::string problemWith(std::string_view name);

  const std::filesystem::path& folder() const { return folder_; }

 private:
  std::filesystem::path file(const std::string& name) const;

  std::filesystem::path folder_;
  std::vector<std::string> names_;
};

// Never leaves half a file behind, even if the computer goes down meanwhile.
bool writeFile(const std::filesystem::path& path, std::string_view text);
std::expected<std::string, std::string> readFile(const std::filesystem::path& path);

}  // namespace amp
