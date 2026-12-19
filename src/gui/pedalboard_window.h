#pragma once
#include <string>
#include <vector>

#include "audio/audio_io.h"
#include "board/pedal_library.h"
#include "board/preset_folder.h"
#include "board/session.h"
#include "cabinet/cabinet_folder.h"
#include "engine/engine.h"
#include "gui/board_edits.h"
#include "gui/board_view.h"
#include "gui/level_bar.h"
#include "gui/level_panel.h"
#include "gui/library_panel.h"
#include "gui/preset_panel.h"
#include "gui/settings.h"
#include "gui/tuner_panel.h"
#include "script/script_folder.h"

namespace amp {

// The app on screen: level meters and the output section, presets and the pedal
// library, and the board itself. One at a time, created and used on the main thread.
// Throws std::runtime_error if the computer can't show it.
class PedalboardWindow {
 public:
  PedalboardWindow(Engine& engine, script::ScriptFolder& scripts, CabinetFolder& cabinets,
                   const PedalLibrary& library, PresetFolder& presets, Session& session,
                   const AudioIO& audio, StreamDescription stream);
  ~PedalboardWindow();
  PedalboardWindow(const PedalboardWindow&) = delete;
  PedalboardWindow& operator=(const PedalboardWindow&) = delete;

  bool shouldClose() const;
  void drawFrame();

 private:
  void handleKeys();
  // What is on the board, how its knobs look, and the way to the tuner and the level.
  void drawBoardHeader();
  void drawRetune(float width);
  void setRetune(int semitones);
  struct Problem {
    std::string place;
    std::string message;
  };
  std::vector<Problem> problems() const;
  void drawStatus();
  std::filesystem::path settingsFile() const { return presets_.folder() / ".settings"; }

  Engine& engine_;
  script::ScriptFolder& scripts_;
  CabinetFolder& cabinets_;
  PresetFolder& presets_;
  Session& session_;
  const AudioIO& audio_;
  StreamDescription stream_;
  Settings settings_;
  BoardEdits edits_;
  LevelBar levelBar_;
  PresetPanel presetPanel_;
  LibraryPanel libraryPanel_;
  BoardView boardView_;
  TunerPanel tunerPanel_;
  LevelPanel levelPanel_;
  // What takes up the space below the header.
  enum class Page { board, tuner, level };
  Page page_ = Page::board;
  void show(Page page);
  double nextHousekeeping_ = 0.0;
};

}  // namespace amp
