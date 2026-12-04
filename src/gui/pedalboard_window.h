#pragma once
#include "audio/audio_io.h"
#include "engine/engine.h"
#include "script/script_folder.h"

namespace amp {

// The board on screen: level meters, the output section and one panel per pedal.
// One at a time, created and used on the main thread.
class PedalboardWindow {
 public:
  PedalboardWindow(Engine& engine, script::ScriptFolder& scripts, const AudioIO& audio,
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
  void drawBoard(float height);
  void drawPedal(std::size_t slot, float width);
  void drawProblems() const;
  void drawStatus();

  Engine& engine_;
  script::ScriptFolder& scripts_;
  const AudioIO& audio_;
  StreamDescription stream_;
  Meter input_;
  Meter output_;
  float limiterDb_ = 0.0f;
  float gainDb_ = 0.0f;
};

}  // namespace amp
