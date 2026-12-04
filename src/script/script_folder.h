#pragma once
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "engine/pedal_chain.h"
#include "script/program.h"

namespace amp::script {

// The *.pedal files in a folder, as pedals to put on the board. Saving a file also
// updates every copy of its pedal that is on the board already. While a file has an
// error, its last working version stays in use, and copies on the board outlive
// their file.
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

  // The pedals there are, without the ones that have never worked.
  std::vector<std::string> names() const;
  // Null if there is no such pedal.
  std::shared_ptr<Pedal> create(const std::string& name) const;

 private:
  using Clock = std::chrono::steady_clock;

  struct Script {
    std::filesystem::file_time_type modified{};
    std::uintmax_t size = 0;
    std::string name = {};
    std::optional<Program> program = {};  // the last version that worked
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
