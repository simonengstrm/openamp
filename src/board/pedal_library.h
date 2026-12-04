#pragma once
#include <memory>
#include <string>
#include <vector>

#include "engine/pedal.h"
#include "script/script_folder.h"

namespace amp {

// Every kind of pedal that can be put on the board.
class PedalLibrary {
 public:
  struct Entry {
    std::string type;  // see Pedal::type()
    std::string name;
  };

  explicit PedalLibrary(const script::ScriptFolder& scripts);

  const std::vector<Entry>& builtIn() const { return builtIn_; }
  std::vector<Entry> scripts() const;

  // A new pedal with its knobs at their defaults, switched off. Null if there is no
  // such type, for example because its script was deleted.
  std::shared_ptr<Pedal> create(const std::string& type) const;

 private:
  const script::ScriptFolder& scripts_;
  std::vector<Entry> builtIn_;
};

}  // namespace amp
