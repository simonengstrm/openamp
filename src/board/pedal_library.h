#pragma once
#include <memory>
#include <string>
#include <vector>

#include "cabinet/cabinet_folder.h"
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

  // The round trip is for the looper, see there.
  PedalLibrary(const script::ScriptFolder& scripts, CabinetFolder& cabinets,
               double roundTripSeconds = 0.0);

  const std::vector<Entry>& builtIn() const { return builtIn_; }
  std::vector<Entry> scripts() const;
  // The ones that come with the app, then the user's.
  std::vector<Entry> cabinets() const;
  static bool isCabinet(const std::string& type);

  // A new pedal with its knobs at their defaults, switched off. Null if there is no
  // such type, for example because its file was deleted, or if it doesn't work.
  std::shared_ptr<Pedal> create(const std::string& type) const;

 private:
  const script::ScriptFolder& scripts_;
  CabinetFolder& cabinets_;
  double roundTripSeconds_;
  std::vector<Entry> builtIn_;
};

}  // namespace amp
