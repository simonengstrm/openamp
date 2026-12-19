#include "session.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <system_error>
#include <utility>

#include "text/parse_number.h"

namespace amp {

Session::Session(Engine& engine, const PedalLibrary& library, PresetFolder& presets)
    : engine_(engine), library_(library), presets_(presets), savedText_(capture(engine).toText()) {}

bool Session::isChanged() const { return capture(engine_).toText() != savedText_; }

void Session::put(const Preset& preset) {
  message_.clear();
  for (const std::string& missing : apply(preset, engine_, library_)) {
    message_ += std::format(
        "{}{}", message_.empty() ? "Left out, because it's missing or broken: " : ", ", missing);
  }
}

void Session::keepUnsaved() {
  if (engine_.chain().size() == 0) return;
  if (isChanged()) previous_ = Board{name_, capture(engine_), savedText_};
}

void Session::open(const std::string& name) {
  const auto preset = presets_.load(name);
  if (!preset) {
    message_ = preset.error();
    return;
  }
  keepUnsaved();
  put(*preset);
  name_ = name;
  savedText_ = capture(engine_).toText();
}

bool Session::save(const std::string& name) {
  const Preset preset = capture(engine_);
  if (const auto saved = presets_.save(name, preset); !saved) {
    message_ = saved.error();
    return false;
  }
  message_.clear();
  name_ = name;
  savedText_ = preset.toText();
  return true;
}

void Session::remove(const std::string& name) {
  const auto removed = presets_.remove(name);
  message_ = removed ? "" : removed.error();
  if (!removed) return;
  // The sound stays, but now it isn't saved anywhere.
  if (name_ == name) {
    name_.clear();
    savedText_.clear();
  }
  if (previous_ && previous_->name == name) {
    previous_->name.clear();
    previous_->savedText.clear();
  }
}

bool Session::rename(const std::string& from, const std::string& to) {
  if (const auto renamed = presets_.rename(from, to); !renamed) {
    message_ = renamed.error();
    return false;
  }
  message_.clear();
  if (name_ == from) name_ = to;
  if (previous_ && previous_->name == from) previous_->name = to;
  return true;
}

void Session::clear() {
  keepUnsaved();
  put(Preset{});
  name_.clear();
  savedText_ = capture(engine_).toText();
}

void Session::goBack() {
  if (!previous_) return;
  Board board = std::move(*previous_);
  previous_.reset();
  keepUnsaved();
  put(board.preset);
  name_ = std::move(board.name);
  savedText_ = std::move(board.savedText);
}

void Session::restore() {
  const auto text = readFile(file());
  if (!text) return;  // first run
  // The first line is the preset's name, the rest is a preset itself.
  const std::size_t end = text->find('\n');
  if (!text->starts_with("# ") || end == std::string::npos) return;
  const auto board = Preset::fromText(std::string_view(*text).substr(end));
  if (!board) return;

  // The volume, which goes with the app rather than the preset, on the second line.
  constexpr std::string_view volume = "\nvolume ";
  if (std::string_view(*text).substr(end).starts_with(volume)) {
    const std::size_t from = end + volume.size();
    const std::size_t to = text->find_first_of("\r\n", from);
    if (const auto db = parseNumber(std::string_view(*text).substr(from, to - from))) {
      engine_.setGainDb(std::clamp(static_cast<float>(*db), Engine::minGainDb, Engine::maxGainDb));
    }
  }

  std::string name = text->substr(2, end - 2);
  const auto preset = name.empty() ? std::unexpected(std::string()) : presets_.load(name);
  if (preset) {
    // Once through the board, so that both go through the same rounding.
    put(*preset);
    savedText_ = capture(engine_).toText();
    name_ = std::move(name);
  } else {
    savedText_.clear();
  }
  put(*board);
  // A script that doesn't work right now may well do so again in a moment.
  if (!message_.empty()) previous_ = Board{name_, *board, savedText_};
}

void Session::store() {
  // Rounded, or it would come back as a tiny number when at zero.
  const float volumeDb = std::round(engine_.gainDb() * 1000.0f) / 1000.0f + 0.0f;
  std::string text =
      std::format("# {}\nvolume {:.5g}\n\n{}", name_, volumeDb, capture(engine_).toText());
  if (text == storedText_) return;
  std::error_code error;
  std::filesystem::create_directories(presets_.folder(), error);
  if (writeFile(file(), text)) storedText_ = std::move(text);
}

}  // namespace amp
