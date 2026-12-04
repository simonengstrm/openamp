#pragma once
#include <array>
#include <string>

#include "board/preset_folder.h"
#include "board/session.h"

namespace amp {

// The list of saved presets, and the buttons to save, rename and delete them.
class PresetPanel {
 public:
  PresetPanel(Session& session, PresetFolder& presets);

  void draw(float width, float height);

 private:
  enum class Dialog { none, saveAs, rename, remove };

  void drawList(float height);
  void open(Dialog dialog, const std::string& name);
  void drawDialog();
  // Returns whether the dialog is done.
  bool drawNameDialog();
  bool drawRemoveDialog();

  Session& session_;
  PresetFolder& presets_;
  Dialog dialog_ = Dialog::none;
  bool opening_ = false;
  std::string target_;  // the preset that the dialog is about
  std::array<char, 128> input_{};
};

}  // namespace amp
