#pragma once
#include <array>
#include <string>

#include "board/preset_folder.h"
#include "board/session.h"

namespace amp {

// The saved presets, folded up by the first word of their names, and the buttons to save, rename
// and delete them.
class PresetPanel {
 public:
  PresetPanel(Session& session, PresetFolder& presets);

  void draw(float width, float height);

 private:
  enum class Dialog { none, saveAs, rename, remove };

  void drawSearch();
  void drawList(float height);
  void drawGroups();
  void drawMatches();
  // Opens the preset when clicked.
  void drawPreset(const std::string& name);
  void open(Dialog dialog, const std::string& name);
  void drawDialog();
  // Returns whether the dialog is done.
  bool drawNameDialog();
  bool drawRemoveDialog();

  Session& session_;
  PresetFolder& presets_;
  std::array<char, 64> search_{};
  bool searchEntered_ = false;
  std::string openGroup_;  // one at a time, to keep the list short
  bool isGroupOpen_ = false;
  std::string shown_;   // the preset whose group was last opened by itself
  std::string chosen_;  // clicked in this frame
  Dialog dialog_ = Dialog::none;
  bool opening_ = false;
  std::string target_;  // the preset that the dialog is about
  std::array<char, 128> input_{};
};

}  // namespace amp
