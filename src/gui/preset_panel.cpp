#include "preset_panel.h"

#include <algorithm>
#include <format>
#include <string_view>
#include <vector>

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
  theme::heading("PRESETS");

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

  drawSearch();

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
  if (!message.empty()) theme::warning(message);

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

  chosen_.clear();
  if (search_.front() != '\0') {
    drawMatches();
  } else {
    drawGroups();
  }
  ImGui::EndChild();
  // Not before the list is done, which may change with it.
  if (!chosen_.empty()) session_.open(chosen_);
}

void PresetPanel::drawSearch() {
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {8, 5});
  const bool isEmpty = search_.front() == '\0';
  const float clearWidth = isEmpty ? 0.0f : ImGui::GetFrameHeight() + 6.0f;
  ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - clearWidth);
  searchEntered_ = ImGui::InputTextWithHint(
      "##search", "Search, such as lead", search_.data(), search_.size(),
      ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_EscapeClearsAll);
  if (!isEmpty) {
    ImGui::SameLine(0, 6);
    if (ImGui::Button("x##clear search", {ImGui::GetFrameHeight(), 0})) search_.fill('\0');
    ImGui::SetItemTooltip("Show all presets");
  }
  ImGui::PopStyleVar();
}

void PresetPanel::drawMatches() {
  bool isFirst = true;
  for (const std::string& name : presets_.names()) {
    if (!matchesSearch(name, search_.data())) continue;
    if (isFirst && searchEntered_) chosen_ = name;
    isFirst = false;
    drawPreset(name);
  }
  if (isFirst) ImGui::TextDisabled("No preset is called that.");
}

void PresetPanel::drawGroups() {
  const std::vector<PresetGroup> groups = groupPresets(presets_.names());
  // A preset that was just opened or saved shows up in the list.
  const bool isNew = shown_ != session_.name();
  if (isNew) {
    shown_ = session_.name();
    for (const PresetGroup& group : groups) {
      if (std::ranges::count(group.presets, shown_) == 0) continue;
      openGroup_ = group.name;
      isGroupOpen_ = true;
    }
  }

  for (const PresetGroup& group : groups) {
    // Nothing to fold up if no two names begin alike.
    const bool isOnly = groups.size() == 1 && group.name.empty();
    if (!isOnly) {
      const bool isOpen = isGroupOpen_ && openGroup_ == group.name;
      const bool hasCurrent = std::ranges::count(group.presets, session_.name()) > 0;
      ImGui::SetNextItemOpen(isOpen);
      ImGui::PushStyleColor(ImGuiCol_Text, hasCurrent ? theme::accent : theme::text);
      const std::string label =
          std::format("{}###group {}", group.name.empty() ? "Others" : group.name, group.name);
      ImGui::TreeNodeEx(label.c_str(), ImGuiTreeNodeFlags_SpanAvailWidth |
                                           ImGuiTreeNodeFlags_NoTreePushOnOpen |
                                           ImGuiTreeNodeFlags_NoAutoOpenOnLog);
      ImGui::PopStyleColor();
      if (ImGui::IsItemToggledOpen()) {
        isGroupOpen_ = !isOpen;
        openGroup_ = group.name;
      }
      const ImVec2 corner = ImGui::GetItemRectMin();
      theme::drawText({ImGui::GetItemRectMax().x - 8.0f, corner.y + 1.0f},
                      std::to_string(group.presets.size()),
                      {.size = 16.0f, .color = theme::dimText}, theme::Align::right);
      if (!isOpen) continue;
      ImGui::Indent(18.0f);
    }
    for (const std::string& name : group.presets) {
      drawPreset(name);
      if (isNew && name == shown_) ImGui::SetScrollHereY();
    }
    if (!isOnly) ImGui::Unindent(18.0f);
  }
}

void PresetPanel::drawPreset(const std::string& name) {
  const std::string label = std::format(" {}###{}", name, name);
  if (ImGui::Selectable(label.c_str(), name == session_.name())) chosen_ = name;
  ImGui::SetItemTooltip("Right-click to rename or delete");
  if (ImGui::BeginPopupContextItem()) {
    if (ImGui::MenuItem("Rename")) open(Dialog::rename, name);
    if (ImGui::MenuItem("Delete")) open(Dialog::remove, name);
    ImGui::EndPopup();
  }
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
    theme::warning(problem);
  } else {
    ImGui::TextDisabled("%s", replaces ? "This replaces the one with that name." : "");
  }

  ImGui::BeginDisabled(!problem.empty());
  const bool clicked = theme::mainButton(renaming   ? "Rename###ok"
                                         : replaces ? "Replace###ok"
                                                    : "Save###ok",
                                         theme::accent, {110, 0});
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
  const bool confirmed = theme::mainButton("Delete", theme::bad, {110, 0});
  if (confirmed) session_.remove(target_);
  ImGui::SameLine();
  return ImGui::Button("Cancel", {110, 0}) || confirmed;
}

}  // namespace amp
