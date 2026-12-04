#pragma once
#include <optional>
#include <string>
#include <string_view>

#include "board/pedal_library.h"
#include "board/preset.h"
#include "board/preset_folder.h"
#include "engine/engine.h"

namespace amp {

// Which preset is being worked on, whether the board still matches it, and the board
// as it was left the last time. Nothing here asks "are you sure": whatever replaces
// an unsaved board keeps it, to go back to.
class Session {
 public:
  Session(Engine& engine, const PedalLibrary& library, PresetFolder& presets);

  // The preset last loaded or saved. Empty for a board that isn't one yet.
  const std::string& name() const { return name_; }
  bool isChanged() const;

  void open(const std::string& name);
  // Overwrites. Returns whether it worked.
  bool save(const std::string& name);
  void remove(const std::string& name);
  bool rename(const std::string& from, const std::string& to);
  // Starts over with nothing on the board.
  void clear();

  // The changed board that was replaced last, if any.
  bool canGoBack() const { return previous_.has_value(); }
  const std::string& previousName() const { return previous_->name; }
  void goBack();

  // What the user should know about the last action. Empty if it simply worked.
  const std::string& message() const { return message_; }

  // Between runs of the app. store() is cheap when nothing has changed.
  void restore();
  void store();

 private:
  struct Board {
    std::string name;
    Preset preset;
    std::string savedText;
  };

  void put(const Preset& preset);
  void keepUnsaved();
  std::filesystem::path file() const { return presets_.folder() / ".session"; }

  Engine& engine_;
  const PedalLibrary& library_;
  PresetFolder& presets_;
  std::string name_;
  std::string savedText_;  // the board when it was last in step with its preset
  std::string storedText_;
  std::optional<Board> previous_;
  std::string message_;
};

}  // namespace amp
