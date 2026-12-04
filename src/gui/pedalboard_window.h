#pragma once
#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "audio/audio_io.h"
#include "board/pedal_library.h"
#include "board/preset_folder.h"
#include "board/session.h"
#include "engine/engine.h"
#include "gui/preset_panel.h"
#include "script/script_folder.h"

namespace amp {

// The app on screen: level meters and the output section, presets and the pedal
// library, and the board itself with one panel per pedal. One at a time, created and used on the
// main thread.
class PedalboardWindow {
 public:
  PedalboardWindow(Engine& engine, script::ScriptFolder& scripts, const PedalLibrary& library,
                   PresetFolder& presets, Session& session, const AudioIO& audio,
                   StreamDescription stream);
  ~PedalboardWindow();
  PedalboardWindow(const PedalboardWindow&) = delete;
  PedalboardWindow& operator=(const PedalboardWindow&) = delete;

  bool shouldClose() const;
  void drawFrame();

 private:
  // Guitar peaks jump around far too fast to read, so the bar falls back slowly
  // and the highest peak stays up for a moment.
  struct Meter {
    float barDb = -120.0f;
    float heldDb = -120.0f;
    double heldSince = 0.0;

    void update(float peak, double now, float elapsed);
    void draw(const char* label, float width) const;
  };

  void drawLevels();
  void drawLibrary(float height);
  void drawLibraryEntries(const std::vector<PedalLibrary::Entry>& entries);
  void drawBoard(float height);
  void drawPedal(std::size_t slot, float width);
  // The drop target that the board is, for pedals from the library and its own.
  void receivePedal();
  void addPedal(const std::string& type, std::size_t slot);
  void drawProblems() const;
  void drawStatus();

  Engine& engine_;
  script::ScriptFolder& scripts_;
  const PedalLibrary& library_;
  PresetFolder& presets_;
  Session& session_;
  const AudioIO& audio_;
  StreamDescription stream_;
  PresetPanel presetPanel_;
  Meter input_;
  Meter output_;
  float limiterDb_ = 0.0f;
  double nextHousekeeping_ = 0.0;

  // Where the panels are on screen, for finding the gap to drop a pedal into.
  struct Panel {
    float left;
    float right;
  };
  std::vector<Panel> panels_;
  // What the user did to the board. Done once the frame is drawn, because drawing
  // goes through the very list that this changes.
  std::function<void(PedalChain&)> change_;
  std::optional<std::size_t> scrollTo_;  // a slot that should come into view
};

}  // namespace amp
