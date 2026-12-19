#include "placement.h"

#include <array>
#include <format>
#include <optional>

#include "board/pedal_library.h"

namespace amp {

namespace {

// The usual order, from the guitar to the speakers. The idea behind it: what shapes
// the guitar's own sound goes before the distortion, the amp and its speaker make the
// guitar sound, and what puts that sound in a room or repeats it comes after.
enum class Stage {
  gate,        // sees the guitar before anything adds hiss
  filter,      // wahs react best to the guitar itself
  distortion,  // pushes the amp
  amp,
  cabinet,     // only ever right after the amp
  modulation,  // chorus and the like, as in an amp's effects loop
  echo,
  room,    // hears the echoes too, like a real room
  looper,  // records what you hear
};

struct Known {
  std::string_view type;
  Stage stage;
  PedalAdvice advice;
};

constexpr std::array known = {
    Known{"builtin:Gate",
          Stage::gate,
          {"Silences hum and hiss between notes.",
           "First, right after the guitar, where it hears your playing best. After a reverb or "
           "echo it would cut off their tails."}},
    Known{"builtin:Filter",
          Stage::filter,
          {"Takes away treble. With a lot of resonance it sounds like a wah stuck in one place.",
           "Early, before any distortion, like a wah pedal."}},
    Known{"script:auto_wah",
          Stage::filter,
          {"A wah that opens the harder you pick.",
           "Early, before any distortion, so that it hears how hard you pick."}},
    Known{"builtin:Drive",
          Stage::distortion,
          {"Distortion of its own.",
           "Before the amp. On a board without an amp, put a cabinet after it, or it sounds "
           "fizzy."}},
    Known{"script:overdrive",
          Stage::distortion,
          {"A soft overdrive with more middle.",
           "Right in front of the amp. With little drive and a lot of level, it makes the amp "
           "tighter and lets notes sing."}},
    Known{"script:fuzz",
          Stage::distortion,
          {"Thick, harsh distortion.",
           "Near the start, before the amp. Fuzz likes the guitar's own signal best."}},
    Known{"builtin:Amp",
          Stage::amp,
          {"A tube amp, from clean to high gain.",
           "After the drives and the wah, and right before a cabinet. Echo and reverb go after "
           "the cabinet."}},
    Known{"cabinet:",
          Stage::cabinet,
          {"The speaker and the microphone in front of it. It turns what the amp sends out "
           "into the sound of a guitar.",
           "Right after the amp, always."}},
    Known{"ir:",
          Stage::cabinet,
          {"A speaker recorded as an impulse response.", "Right after the amp, always."}},
    Known{"script:chorus",
          Stage::modulation,
          {"Thickens the sound, as if two guitars played.",
           "After the amp and cabinet, before echo and reverb. In front of the amp it sounds "
           "rougher."}},
    Known{"script:phaser",
          Stage::modulation,
          {"A sweeping, swirling sound.",
           "After the amp and cabinet for a clear sweep. In front of the amp it sounds like the "
           "seventies, which is also good."}},
    Known{"script:tremolo",
          Stage::modulation,
          {"Makes the volume go up and down.",
           "After the amp and cabinet. In front of a distorted amp, most of the effect is lost."}},
    Known{"script:vibrato",
          Stage::modulation,
          {"Makes the pitch wobble, like a worn tape.",
           "After the amp and cabinet, before echo and reverb. In front of a clean amp it sounds "
           "much the same."}},
    Known{"builtin:Delay",
          Stage::echo,
          {"Repeats what you play.",
           "After the amp and cabinet, so the repeats stay clear. Before a distorted amp they "
           "turn to mush."}},
    Known{"script:echo",
          Stage::echo,
          {"Repeats that get darker each time, like a tape echo.",
           "After the amp and cabinet, so the repeats stay clear. Before a distorted amp they "
           "turn to mush."}},
    Known{"script:reverb",
          Stage::room,
          {"The sound of a room, from small to a church.",
           "Near the end, after any echo: a real room hears the echoes too."}},
    Known{"builtin:Looper",
          Stage::looper,
          {"Records loops to play over.",
           "Last, so that it records the sound you hear. Loops keep playing when you change "
           "presets."}},
};

const Known* find(std::string_view type) {
  for (const Known& entry : known) {
    // Cabinets are known by their kind; the rest by their full type.
    const bool isKind = entry.type.ends_with(':');
    if (isKind ? type.starts_with(entry.type) : type == entry.type) return &entry;
  }
  return nullptr;
}

std::optional<Stage> stageOf(std::string_view type) {
  const Known* entry = find(type);
  return entry ? std::optional(entry->stage) : std::nullopt;
}

bool isDistortion(std::string_view type) {
  const std::optional<Stage> stage = stageOf(type);
  return stage == Stage::distortion || stage == Stage::amp;
}

bool isTail(std::string_view type) {
  const std::optional<Stage> stage = stageOf(type);
  return stage == Stage::echo || stage == Stage::room;
}

}  // namespace

const PedalAdvice* adviceFor(std::string_view type) {
  const Known* entry = find(type);
  return entry ? &entry->advice : nullptr;
}

std::size_t usualSlot(const std::vector<std::string>& types, std::string_view type) {
  const std::optional<Stage> stage = stageOf(type);
  if (!stage) return types.size();
  // In front of the first one that goes later. The user's own pedals stay where they are.
  for (std::size_t slot = 0; slot < types.size(); slot++) {
    const std::optional<Stage> other = stageOf(types[slot]);
    if (other && *other > *stage) return slot;
  }
  return types.size();
}

std::vector<std::string> orderTips(const std::vector<std::string>& types,
                                   const std::vector<std::string>& names) {
  std::vector<std::string> tips;
  std::optional<std::size_t> firstAmp, lastAmp, firstCabinet, lastCabinet;
  for (std::size_t slot = 0; slot < types.size(); slot++) {
    const std::optional<Stage> stage = stageOf(types[slot]);
    if (stage == Stage::amp) {
      if (!firstAmp) firstAmp = slot;
      lastAmp = slot;
    }
    if (stage == Stage::cabinet) {
      if (!firstCabinet) firstCabinet = slot;
      lastCabinet = slot;
    }
  }

  if (firstAmp && firstCabinet && *firstCabinet < *firstAmp) {
    tips.push_back(
        "The cabinet comes before the amp. Move it right after the amp: a speaker can only "
        "play what the amp sends it.");
  } else if (lastAmp && (!lastCabinet || *lastCabinet < *lastAmp)) {
    tips.push_back(
        "Nothing after the amp plays the part of its speaker, so it sounds harsh. Put a cabinet "
        "right after it.");
  }

  // Each kind of mistake once, for the first pedal that makes it.
  for (std::size_t slot = 0; slot < types.size(); slot++) {
    if (!isTail(types[slot])) continue;
    for (std::size_t later = slot + 1; later < types.size(); later++) {
      if (!isDistortion(types[later])) continue;
      tips.push_back(std::format(
          "The {} comes before the {}, which distorts its repeats too. It usually sounds "
          "clearer after the amp and cabinet.",
          names[slot], names[later]));
      slot = types.size();
      break;
    }
  }
  for (std::size_t slot = 0; slot < types.size(); slot++) {
    if (stageOf(types[slot]) != Stage::gate) continue;
    for (std::size_t earlier = 0; earlier < slot; earlier++) {
      if (!isTail(types[earlier])) continue;
      tips.push_back(std::format(
          "The {} comes after the {} and cuts its tail off as it fades. Put the gate first.",
          names[slot], names[earlier]));
      slot = types.size();
      break;
    }
  }
  return tips;
}

std::size_t usualSlotOn(const PedalChain& chain, std::string_view type) {
  std::vector<std::string> types;
  for (std::size_t slot = 0; slot < chain.size(); slot++) types.push_back(chain.at(slot).type());
  return usualSlot(types, type);
}

std::vector<std::string> orderTipsFor(const PedalChain& chain) {
  std::vector<std::string> types, names;
  for (std::size_t slot = 0; slot < chain.size(); slot++) {
    types.push_back(chain.at(slot).type());
    names.push_back(chain.at(slot).name());
  }
  return orderTips(types, names);
}

}  // namespace amp
