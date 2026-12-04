#pragma once
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

#include "engine/pedal_chain.h"

namespace amp::script {

// Keeps the pedals on the board in step with the *.pedal files in a folder: a new
// file adds a pedal, saving one replaces its pedal, deleting one removes it. While
// a file has an error, its last working version keeps playing.
class ScriptFolder {
 public:
  struct Problem {
    std::string file;
    int line;  // 0 if it isn't about any one line
    std::string message;
  };

  ScriptFolder(std::filesystem::path folder, PedalChain& chain, double sampleRate);

  // Call often, from the thread that controls the chain. Looks at the folder a few
  // times per second and does nothing the rest of the time.
  void poll();
  // Looks right away.
  void scan();

  const std::filesystem::path& folder() const { return folder_; }
  bool exists() const { return exists_; }
  std::vector<Problem> problems() const;

 private:
  using Clock = std::chrono::steady_clock;

  struct Script {
    std::filesystem::file_time_type modified{};
    std::uintmax_t size = 0;
    const Pedal* pedal = nullptr;  // owned by the chain; null until it first compiles
    std::vector<Problem> problems = {};
    Clock::time_point lastSeen{};
  };

  void load(const std::filesystem::path& path, Script& script);

  std::filesystem::path folder_;
  PedalChain& chain_;
  double sampleRate_;
  bool exists_ = false;
  std::map<std::filesystem::path, Script> scripts_;
  Clock::time_point nextScan_{};
};

}  // namespace amp::script
