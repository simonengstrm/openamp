#include "preset_panel.h"

#include <algorithm>
#include <format>
#include <string_view>

#include "imgui.h"
#include "theme.h"

namespace amp {

namespace {

constexpr const char* dialogId = "###preset dialog";
constexpr float dialogWidth = 340.0f;

std::string_view withoutSpaces(std::string_view text) {
  const std::size_t begin = text.find_first_not_of(' ');
  if (begin == std::string_view::npos) return {};
  return text.substr(begin, text.find_last_not_of(' ') - begin + 1);
}

}  // namespace

PresetPanel::PresetPanel(Session& session, PresetFolder& presets)
    : session_(session), presets_(presets) {}

void PresetPanel::draw(float width, float height) {
  ImGui::BeginChild("presets", {width, height}, ImGuiChildFlags_Borders);
  ImGui::TextColored(theme::heading, "Presets");

  const bool changed = session_.isChanged();
  const float third = (ImGui::GetContentRegionAvail().x - 2 * 6) / 3;
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {2, 5});
  ImGui::BeginDisabled(!changed && !session_.name().empty());
  if (ImGui::Button("Save", {third, 0})) {
    if (session_.name().empty()) {
      open(Dialog::saveAs, "");
    } else {
      session_.save(session_.name());
    }
  }
  ImGui::EndDisabled();
  ImGui::SameLine(0, 6);
  if (ImGui::Button("Save as", {third, 0})) open(Dialog::saveAs, session_.name());
  ImGui::SameLine(0, 6);
  if (ImGui::Button("Clear", {third, 0})) session_.clear();
  ImGui::SetItemTooltip("Start over with an empty board");
  ImGui::PopStyleVar();

  // Whatever goes below the list has to be measured first.
  const float wrap = ImGui::GetContentRegionAvail().x;
  const std::string back = !session_.canGoBack() ? ""
                           : session_.previousName().empty()
                               ? "Back to unsaved board"
                               : std::format("Back to changed {}", session_.previousName());
  const std::string message = session_.message();
  float below = 0.0f;
  if (!back.empty()) below += ImGui::GetFrameHeightWithSpacing();
  if (!message.empty()) {
    below += ImGui::CalcTextSize(message.c_str(), nullptr, false, wrap).y +
             ImGui::GetStyle().ItemSpacing.y;
  }
  drawList(std::max(40.0f, ImGui::GetContentRegionAvail().y - below));

  if (!back.empty() && ImGui::Button((back + "###back").c_str(), {-1, 0})) session_.goBack();
  if (!message.empty()) {
    ImGui::PushStyleColor(ImGuiCol_Text, theme::warningText);
    ImGui::TextWrapped("%s", message.c_str());
    ImGui::PopStyleColor();
  }

  // Out here because a popup has to be opened and drawn by the same window.
  drawDialog();
  ImGui::EndChild();
}

void PresetPanel::drawList(float height) {
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0, 0});
  ImGui::BeginChild("list", {0, height});
  ImGui::PopStyleVar();
  if (presets_.names().empty()) {
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextDisabled("Nothing saved yet. \"Save\" keeps the board as it is now.");
    ImGui::PopTextWrapPos();
  }

  const std::string* chosen = nullptr;
  for (const std::string& name : presets_.names()) {
    const bool current = name == session_.name();
    const std::string label =
        std::format(" {}{}###{}", name, current && session_.isChanged() ? "  (changed)" : "", name);
    if (ImGui::Selectable(label.c_str(), current)) chosen = &name;
    ImGui::SetItemTooltip("Right-click to rename or delete");
    if (ImGui::BeginPopupContextItem()) {
      if (ImGui::MenuItem("Rename")) open(Dialog::rename, name);
      if (ImGui::MenuItem("Delete")) open(Dialog::remove, name);
      ImGui::EndPopup();
    }
  }
  if (chosen) session_.open(*chosen);
  ImGui::EndChild();
}

void PresetPanel::open(Dialog dialog, const std::string& name) {
  dialog_ = dialog;
  opening_ = true;
  target_ = name;
  input_.fill('\0');
  std::ranges::copy_n(name.begin(),
                      static_cast<std::ptrdiff_t>(std::min(name.size(), input_.size() - 1)),
                      input_.begin());
}

void PresetPanel::drawDialog() {
  if (opening_) ImGui::OpenPopup(dialogId);
  const char* title = dialog_ == Dialog::saveAs   ? "Save preset"
                      : dialog_ == Dialog::rename ? "Rename preset"
                                                  : "Delete preset";
  ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, {0.5f, 0.5f});
  ImGui::SetNextWindowSize({dialogWidth, 0});
  if (!ImGui::BeginPopupModal((std::string(title) + dialogId).c_str(), nullptr,
                              ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove)) {
    return;
  }
  const bool done = dialog_ == Dialog::remove ? drawRemoveDialog() : drawNameDialog();
  if (done || ImGui::IsKeyPressed(ImGuiKey_Escape, false)) ImGui::CloseCurrentPopup();
  opening_ = false;
  ImGui::EndPopup();
}

bool PresetPanel::drawNameDialog() {
  const bool renaming = dialog_ == Dialog::rename;
  if (opening_) ImGui::SetKeyboardFocusHere();
  ImGui::SetNextItemWidth(-1);
  const bool entered = ImGui::InputTextWithHint(
      "##name", "name", input_.data(), input_.size(),
      ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);

  const std::string name(withoutSpaces(input_.data()));
  std::string problem = PresetFolder::problemWith(name);
  const bool replaces = !renaming && problem.empty() && presets_.contains(name);
  if (renaming && problem.empty() && !presets_.canRename(target_, name)) {
    problem = "There already is one called that";
  }
  // An empty line if there is nothing to say, so that the buttons don't jump.
  if (!problem.empty() && !name.empty()) {
    ImGui::TextColored(theme::warningText, "%s", problem.c_str());
  } else {
    ImGui::TextDisabled("%s", replaces ? "This replaces the one with that name." : "");
  }

  ImGui::BeginDisabled(!problem.empty());
  const bool clicked = ImGui::Button(renaming   ? "Rename###ok"
                                     : replaces ? "Replace###ok"
                                                : "Save###ok",
                                     {110, 0});
  ImGui::EndDisabled();
  ImGui::SameLine();
  if (ImGui::Button("Cancel", {110, 0})) return true;
  if (!problem.empty() || !(clicked || entered)) return false;
  if (renaming) {
    session_.rename(target_, name);
  } else {
    session_.save(name);
  }
  return true;
}

bool PresetPanel::drawRemoveDialog() {
  ImGui::TextWrapped("Delete \"%s\" for good?", target_.c_str());
  ImGui::Dummy({0, 4});
  const bool confirmed = ImGui::Button("Delete", {110, 0});
  if (confirmed) session_.remove(target_);
  ImGui::SameLine();
  return ImGui::Button("Cancel", {110, 0}) || confirmed;
}

}  // namespace amp
