#include "cabinet_folder.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <system_error>
#include <utility>

#include "wav_file.h"

namespace amp {

namespace {

constexpr double maxSeconds = 10.0;
constexpr std::size_t maxFiles = 5000;  // in case this is pointed at a whole disk

std::string utf8(const std::filesystem::path& path) {
  const std::u8string text = path.generic_u8string();
  return {text.begin(), text.end()};
}

bool isWavFile(const std::filesystem::path& path) {
  std::string extension = utf8(path.extension());
  for (char& c : extension) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return extension == ".wav";
}

}  // namespace

CabinetFolder::CabinetFolder(std::filesystem::path folder) : folder_(std::move(folder)) {
  refresh();
}

void CabinetFolder::refresh() {
  files_.clear();
  // Files come and go while this runs, so nothing here may throw.
  std::error_code error;
  std::filesystem::recursive_directory_iterator entry(
      folder_, std::filesystem::directory_options::skip_permission_denied, error);
  const std::filesystem::recursive_directory_iterator end;
  for (; !error && entry != end && files_.size() < maxFiles; entry.increment(error)) {
    const std::filesystem::path& path = entry->path();
    std::error_code ignored;
    if (!isWavFile(path) || !entry->is_regular_file(ignored)) continue;
    files_.emplace(utf8(path.lexically_relative(folder_).replace_extension()), path);
  }
  std::erase_if(problems_, [&](const auto& problem) { return !files_.contains(problem.first); });
}

std::vector<std::string> CabinetFolder::names() const {
  std::vector<std::string> names;
  for (const auto& file : files_) names.push_back(file.first);
  return names;
}

std::shared_ptr<Cabinet> CabinetFolder::create(const std::string& type, const std::string& name) {
  const auto file = files_.find(name);
  if (file == files_.end()) return nullptr;
  problems_.erase(name);
  auto wav = readWavFile(file->second, maxSeconds);
  if (!wav) {
    problems_[name] = wav.error();
    return nullptr;
  }
  if (std::ranges::all_of(wav->samples, [](float x) { return std::abs(x) < 1e-6f; })) {
    problems_[name] = "there is nothing but silence in it";
    return nullptr;
  }
  return std::make_shared<Cabinet>(type, name,
                                   ImpulseResponse{wav->sampleRate, std::move(wav->samples)});
}

std::vector<CabinetFolder::Problem> CabinetFolder::problems() const {
  std::vector<Problem> problems;
  for (const auto& [name, message] : problems_) problems.push_back({name + ".wav", message});
  return problems;
}

}  // namespace amp
