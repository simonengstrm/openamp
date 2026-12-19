#include "preset_folder.h"

#include <algorithm>
#include <cctype>
#include <format>
#include <fstream>
#include <iterator>
#include <system_error>
#include <utility>

namespace amp {

namespace {

constexpr std::string_view extension = ".preset";
constexpr std::size_t maxNameLength = 60;
constexpr std::uintmax_t maxFileSize = 256 * 1024;

std::filesystem::path pathFrom(std::string_view utf8) {
  return std::filesystem::path(std::u8string(utf8.begin(), utf8.end()));
}

std::string lowercase(std::string_view text) {
  std::string result(text);
  for (char& c : result) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return result;
}

}  // namespace

std::vector<PresetGroup> groupPresets(const std::vector<std::string>& names) {
  std::vector<PresetGroup> groups;
  for (const std::string& name : names) {
    const std::string word = name.substr(0, name.find(' '));
    const auto group = std::ranges::find_if(
        groups, [&](const PresetGroup& g) { return lowercase(g.name) == lowercase(word); });
    if (group == groups.end()) {
      groups.push_back({word, {name}});
    } else {
      group->presets.push_back(name);
    }
  }
  PresetGroup single;
  for (const PresetGroup& group : groups) {
    if (group.presets.size() == 1) single.presets.push_back(group.presets.front());
  }
  std::erase_if(groups, [](const PresetGroup& group) { return group.presets.size() == 1; });
  if (!single.presets.empty()) groups.push_back(std::move(single));
  return groups;
}

bool matchesSearch(std::string_view name, std::string_view search) {
  const std::string in = lowercase(name);
  const std::string words = lowercase(search);
  for (std::size_t from = 0; (from = words.find_first_not_of(' ', from)) != std::string::npos;) {
    const std::size_t to = std::min(words.find(' ', from), words.size());
    if (!in.contains(std::string_view(words).substr(from, to - from))) return false;
    from = to;
  }
  return true;
}

bool writeFile(const std::filesystem::path& path, std::string_view text) {
  std::filesystem::path temporary = path;
  temporary += ".tmp";
  {
    std::ofstream stream(temporary, std::ios::binary | std::ios::trunc);
    stream << text;
    stream.close();
    if (!stream) return false;
  }
  std::error_code error;
  std::filesystem::rename(temporary, path, error);
  return !error;
}

std::expected<std::string, std::string> readFile(const std::filesystem::path& path) {
  std::error_code error;
  const std::uintmax_t size = std::filesystem::file_size(path, error);
  if (error) return std::unexpected("the file can't be read");
  if (size > maxFileSize) return std::unexpected("the file is too large");
  std::ifstream stream(path, std::ios::binary);
  if (!stream) return std::unexpected("the file can't be read");
  return std::string{std::istreambuf_iterator<char>(stream), {}};
}

PresetFolder::PresetFolder(std::filesystem::path folder) : folder_(std::move(folder)) { refresh(); }

void PresetFolder::refresh() {
  names_.clear();
  std::error_code error;
  std::filesystem::directory_iterator entry(folder_, error);
  for (; !error && entry != std::filesystem::directory_iterator{}; entry.increment(error)) {
    if (entry->path().extension() != extension) continue;
    const std::u8string name = entry->path().stem().u8string();
    names_.emplace_back(name.begin(), name.end());
  }
  std::ranges::sort(names_, {}, lowercase);
}

bool PresetFolder::contains(const std::string& name) const {
  // The file system decides: on Windows "Lead" and "lead" are the same file.
  std::error_code error;
  return std::filesystem::exists(file(name), error);
}

bool PresetFolder::canRename(const std::string& from, const std::string& to) const {
  std::error_code error;
  return !contains(to) || std::filesystem::equivalent(file(from), file(to), error);
}

std::filesystem::path PresetFolder::file(const std::string& name) const {
  return folder_ / pathFrom(name + std::string(extension));
}

std::string PresetFolder::problemWith(std::string_view name) {
  if (name.empty()) return "Give it a name";
  if (name.size() > maxNameLength) return "That name is too long";
  const bool forbidden = std::ranges::any_of(name, [](unsigned char c) {
    return c < 32 || std::string_view("<>:\"/\\|?*").contains(static_cast<char>(c));
  });
  if (forbidden) return "A name can't contain  < > : \" / \\ | ? *";
  if (name.front() == ' ' || name.front() == '.' || name.back() == ' ' || name.back() == '.') {
    return "A name can't start or end with a space or a dot";
  }
  // Windows reserves these, whatever comes after a dot.
  const std::string base = lowercase(name.substr(0, name.find('.')));
  const bool device = base == "con" || base == "prn" || base == "aux" || base == "nul" ||
                      (base.size() == 4 && (base.starts_with("com") || base.starts_with("lpt")) &&
                       base[3] >= '0' && base[3] <= '9');
  if (device) return "Windows doesn't allow that name";
  return {};
}

std::expected<Preset, std::string> PresetFolder::load(const std::string& name) const {
  const auto text = readFile(file(name));
  auto preset = text ? Preset::fromText(*text) : std::unexpected(text.error());
  if (!preset) return std::unexpected(std::format("Can't load \"{}\": {}", name, preset.error()));
  return preset;
}

std::expected<void, std::string> PresetFolder::save(const std::string& name, const Preset& preset) {
  if (std::string problem = problemWith(name); !problem.empty()) return std::unexpected(problem);
  std::error_code error;
  std::filesystem::create_directories(folder_, error);
  if (!writeFile(file(name), preset.toText())) {
    return std::unexpected(std::format("Can't save \"{}\". Is the presets folder writable?", name));
  }
  refresh();
  return {};
}

std::expected<void, std::string> PresetFolder::remove(const std::string& name) {
  std::error_code error;
  if (!std::filesystem::remove(file(name), error)) {
    return std::unexpected(std::format("Can't delete \"{}\"", name));
  }
  refresh();
  return {};
}

std::expected<void, std::string> PresetFolder::rename(const std::string& from,
                                                      const std::string& to) {
  if (std::string problem = problemWith(to); !problem.empty()) return std::unexpected(problem);
  if (!canRename(from, to)) {
    return std::unexpected(std::format("There already is a preset called \"{}\"", to));
  }
  std::error_code error;
  std::filesystem::rename(file(from), file(to), error);
  if (error) return std::unexpected(std::format("Can't rename \"{}\"", from));
  refresh();
  return {};
}

}  // namespace amp
