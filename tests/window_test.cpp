// Opens the real window for a moment, without sound, and checks that something is in it.
// Needs a screen, so it isn't one of the tests that always run.
//
//     window_test <folder with pedals> <folder with presets> <picture to write>

#include <raylib.h>

#include <cstdlib>
#include <filesystem>
#include <set>
#include <string>

#include "audio/audio_io.h"
#include "gui/pedalboard_window.h"
#include "text/print.h"

int main(int argc, char* argv[]) {
  if (argc != 4) {
    amp::println(stderr, "usage: window_test <pedals> <presets> <picture>");
    return EXIT_FAILURE;
  }
  constexpr double sampleRate = 48000.0;
  // The window stores the board next to the presets.
  const std::filesystem::path folder = std::filesystem::temp_directory_path() / "amp_window_test";
  std::filesystem::remove_all(folder);
  std::filesystem::copy(argv[2], folder);

  amp::Engine engine;
  engine.prepare(sampleRate);
  amp::script::ScriptFolder scripts(argv[1], engine.chain(), sampleRate);
  scripts.scan();
  amp::CabinetFolder cabinets("no such folder");
  const amp::PedalLibrary library(scripts, cabinets);
  amp::PresetFolder presets(folder);
  amp::Session session(engine, library, presets);
  session.open("Phaser space");
  const amp::AudioIO audio;
  amp::StreamDescription stream{};
  stream.outputName = "no device";
  stream.sampleRate = sampleRate;

  int colors = 0;
  {
    amp::PedalboardWindow window(engine, scripts, cabinets, library, presets, session, audio,
                                 stream);
    for (int i = 0; i < 30; i++) window.drawFrame();
    const Image picture = LoadImageFromScreen();
    ExportImage(picture, argv[3]);
    std::set<int> different;
    for (int y = 0; y < picture.height; y += 3) {
      for (int x = 0; x < picture.width; x += 3) {
        different.insert(ColorToInt(GetImageColor(picture, x, y)));
      }
    }
    colors = static_cast<int>(different.size());
    amp::println("{} x {}, {} colors", picture.width, picture.height, colors);
    UnloadImage(picture);
  }
  std::filesystem::remove_all(folder);
  // The gradients alone have hundreds.
  return engine.chain().size() > 3 && colors > 200 ? EXIT_SUCCESS : EXIT_FAILURE;
}
