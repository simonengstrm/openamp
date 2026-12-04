#include "script_folder.h"

#include <fstream>
#include <iterator>
#include <memory>
#include <system_error>
#include <utility>

#include "script/script_pedal.h"

namespace amp::script {

namespace {

using namespace std::chrono_literals;

constexpr auto scanInterval = 200ms;
// Many editors save by deleting the file and putting a new one in its place.
// The pedal shouldn't vanish from the library in between.
constexpr auto gracePeriod = 1s;
constexpr std::uintmax_t maxFileSize = 256 * 1024;

std::string utf8(const std::filesystem::path& path) {
  const std::u8string text = path.u8string();
  return {text.begin(), text.end()};
}

}  // namespace

ScriptFolder::ScriptFolder(std::filesystem::path folder, PedalChain& chain, double sampleRate)
    : folder_(std::move(folder)), chain_(chain), sampleRate_(sampleRate) {}

void ScriptFolder::poll() {
  if (Clock::now() >= nextScan_) scan();
}

void ScriptFolder::scan() {
  const auto now = Clock::now();
  nextScan_ = now + scanInterval;

  // Files come and go while this runs, so nothing here may throw.
  std::error_code error;
  std::filesystem::directory_iterator entry(folder_, error);
  exists_ = !error;
  for (; !error && entry != std::filesystem::directory_iterator{}; entry.increment(error)) {
    const std::filesystem::path path = entry->path();
    if (path.extension() != ".pedal") continue;
    std::error_code fileError;
    const auto modified = std::filesystem::last_write_time(path, fileError);
    if (fileError) continue;
    const auto size = std::filesystem::file_size(path, fileError);
    if (fileError) continue;

    const auto [known, isNew] = scripts_.try_emplace(path);
    Script& script = known->second;
    script.lastSeen = now;
    if (!isNew && script.modified == modified && script.size == size) continue;
    script.modified = modified;
    script.size = size;
    load(path, script);
  }

  for (auto script = scripts_.begin(); script != scripts_.end();) {
    if (now - script->second.lastSeen < gracePeriod) {
      ++script;
      continue;
    }
    script = scripts_.erase(script);
  }
}

void ScriptFolder::load(const std::filesystem::path& path, Script& script) {
  const std::string file = utf8(path.filename());
  script.problems.clear();

  if (script.size > maxFileSize) {
    script.problems.push_back({file, 0, "this file is too large for a pedal"});
    return;
  }
  std::ifstream stream(path, std::ios::binary);
  if (!stream) {
    // Probably still being written. Forgetting the time makes the next scan retry.
    script.modified = {};
    return;
  }
  const std::string source{std::istreambuf_iterator<char>(stream), {}};

  try {
    script.name = utf8(path.stem());
    script.program = compile(source, sampleRate_);
    for (std::size_t slot = 0; slot < chain_.size(); slot++) {
      if (chain_.at(slot).type() == "script:" + script.name) {
        chain_.replace(slot, std::make_shared<ScriptPedal>(script.name, *script.program));
      }
    }
  } catch (const Error& error) {
    script.problems.push_back({file, error.line, error.what()});
  }
}

std::vector<std::string> ScriptFolder::names() const {
  std::vector<std::string> names;
  for (const auto& entry : scripts_) {
    if (entry.second.program) names.push_back(entry.second.name);
  }
  return names;
}

std::shared_ptr<Pedal> ScriptFolder::create(const std::string& name) const {
  for (const auto& entry : scripts_) {
    const Script& script = entry.second;
    if (script.program && script.name == name) {
      return std::make_shared<ScriptPedal>(script.name, *script.program);
    }
  }
  return nullptr;
}

std::vector<ScriptFolder::Problem> ScriptFolder::problems() const {
  std::vector<Problem> all;
  for (const auto& entry : scripts_) {
    all.insert(all.end(), entry.second.problems.begin(), entry.second.problems.end());
  }
  return all;
}

}  // namespace amp::script
