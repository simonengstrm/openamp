#include "preset.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <format>
#include <memory>
#include <optional>
#include <ranges>

namespace amp {

namespace {

constexpr float minVolumeDb = -40.0f;
constexpr float maxVolumeDb = 40.0f;
constexpr std::size_t maxPedals = 64;  // against damaged files

std::string_view trimmed(std::string_view text) {
  const std::size_t begin = text.find_first_not_of(" \t\r");
  if (begin == std::string_view::npos) return {};
  return text.substr(begin, text.find_last_not_of(" \t\r") - begin + 1);
}

std::optional<float> number(std::string_view text) {
  float value = 0.0f;
  const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
  // from_chars also reads "nan" and "inf".
  if (error != std::errc{} || end != text.data() + text.size() || !std::isfinite(value)) return {};
  return value;
}

}  // namespace

std::string Preset::toText() const {
  // Five digits are finer than any ear, and hide the rounding of knob positions.
  std::string text = std::format("volume {:.5g}\n", volumeDb);
  for (const PedalState& pedal : pedals) {
    text += std::format("\npedal {} {}\n", pedal.enabled ? "on" : "off", pedal.type);
    for (const auto& [name, value] : pedal.knobs) text += std::format("  {} {:.5g}\n", name, value);
  }
  return text;
}

std::expected<Preset, std::string> Preset::fromText(std::string_view text) {
  Preset preset;
  if (text.starts_with("\xEF\xBB\xBF")) text.remove_prefix(3);

  for (int lineNumber = 1; !text.empty(); lineNumber++) {
    const std::size_t end = text.find('\n');
    const std::string_view line = trimmed(text.substr(0, end));
    text.remove_prefix(end == std::string_view::npos ? text.size() : end + 1);
    if (line.empty() || line.starts_with('#')) continue;

    const auto broken = [&] {
      return std::unexpected(std::format("line {} makes no sense: \"{}\"", lineNumber, line));
    };
    const std::size_t space = line.find(' ');
    if (space == std::string_view::npos) return broken();
    const std::string_view word = line.substr(0, space);
    const std::string_view rest = trimmed(line.substr(space));

    // A script may have a knob called "pedal", but that is followed by a number.
    const bool on = rest.starts_with("on ");
    if (word == "pedal" && (on || rest.starts_with("off "))) {
      if (preset.pedals.size() == maxPedals) return std::unexpected("there are too many pedals");
      preset.pedals.push_back({std::string(trimmed(rest.substr(on ? 3 : 4))), on});
      continue;
    }
    // A setting: the number comes last, because names may have spaces in them.
    const std::size_t lastSpace = line.rfind(' ');
    const std::string_view name = trimmed(line.substr(0, lastSpace));
    const auto value = number(line.substr(lastSpace + 1));
    if (!value) return broken();
    if (!preset.pedals.empty()) {
      preset.pedals.back().knobs.emplace_back(name, *value);
    } else if (name == "volume") {
      preset.volumeDb = std::clamp(*value, minVolumeDb, maxVolumeDb);
    } else {
      return broken();
    }
  }
  return preset;
}

Preset capture(Engine& engine) {
  Preset preset{.volumeDb = engine.gainDb()};
  for (std::size_t slot = 0; slot < engine.chain().size(); slot++) {
    const Pedal& pedal = engine.chain().at(slot);
    Preset::PedalState state{pedal.type(), pedal.isEnabled()};
    for (std::size_t i = 0; i < pedal.knobs().size(); i++) {
      const KnobSpec& spec = pedal.knobs()[i];
      // A knob at zero comes back as a tiny number, which would show up as such.
      const float value = pedal.knob(i);
      const bool zero = std::abs(value) < 1e-6f * (spec.max - spec.min);
      state.knobs.emplace_back(spec.name, zero ? 0.0f : value);
    }
    preset.pedals.push_back(std::move(state));
  }
  if (std::abs(preset.volumeDb) < 1e-4f) preset.volumeDb = 0.0f;
  return preset;
}

std::vector<std::string> apply(const Preset& preset, Engine& engine, const PedalLibrary& library) {
  struct Kept {
    std::shared_ptr<Pedal> pedal;
    std::size_t behind;  // how many pedals come after it
  };
  std::vector<Kept> kept;
  PedalChain& chain = engine.chain();
  for (std::size_t slot = 0; slot < chain.size() && !preset.pedals.empty(); slot++) {
    if (chain.at(slot).hasRecording()) kept.push_back({chain.share(slot), chain.size() - 1 - slot});
  }

  std::vector<std::string> missing;
  std::vector<std::shared_ptr<Pedal>> pedals;
  for (const Preset::PedalState& state : preset.pedals) {
    const auto same = std::ranges::find_if(
        kept, [&](const Kept& other) { return other.pedal->type() == state.type; });
    if (same != kept.end()) {
      pedals.push_back(std::move(same->pedal));
      kept.erase(same);
      continue;
    }
    auto pedal = library.create(state.type);
    if (!pedal) {
      missing.push_back(state.type.substr(state.type.find(':') + 1));
      continue;
    }
    for (const auto& [name, value] : state.knobs) {
      const auto knob = std::ranges::find(pedal->knobs(), name, &KnobSpec::name);
      // The script may have lost this knob since.
      if (knob == pedal->knobs().end()) continue;
      pedal->setKnob(static_cast<std::size_t>(knob - pedal->knobs().begin()), value);
    }
    pedal->setEnabled(state.enabled);
    pedals.push_back(std::move(pedal));
  }
  // The last ones first, so that the others are counted as they were.
  for (Kept& other : kept | std::views::reverse) {
    const std::size_t slot = pedals.size() - std::min(other.behind, pedals.size());
    pedals.insert(pedals.begin() + static_cast<std::ptrdiff_t>(slot), std::move(other.pedal));
  }
  engine.setGainDb(preset.volumeDb);
  chain.set(std::move(pedals));
  return missing;
}

}  // namespace amp
