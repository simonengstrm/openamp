#include "tunings.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <sstream>
#include <utility>

namespace amp {

namespace {

Tuning make(std::string group, std::string name, const std::string& strings) {
  Tuning tuning{.name = std::move(name), .group = std::move(group), .strings = {}};
  std::istringstream words(strings);
  for (std::string word; words >> word;) tuning.strings.push_back(parseNote(word));
  return tuning;
}

}  // namespace

double frequencyOf(double number) { return 440.0 * std::exp2((number - 69.0) / 12.0); }
double numberOf(double frequency) { return 69.0 + 12.0 * std::log2(frequency / 440.0); }

Note parseNote(std::string_view text) {
  constexpr std::array semitones{9, 11, 0, 2, 4, 5, 7};  // A to G, above C
  Note note{.name = std::string(text.substr(0, text.size() - 1)), .octave = text.back() - '0'};
  note.number = 12 * (note.octave + 1) + semitones[static_cast<std::size_t>(text.front() - 'A')];
  if (note.name.ends_with('#')) note.number++;
  if (note.name.ends_with('b')) note.number--;
  return note;
}

Note noteFromNumber(int number) {
  constexpr std::array names{"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
  return {.name = names[static_cast<std::size_t>(number % 12)],
          .octave = number / 12 - 1,
          .number = number};
}

std::string Tuning::notes() const {
  std::string text;
  for (const Note& note : strings) {
    if (!text.empty()) text += ' ';
    text += note.name;
  }
  return text;
}

const std::vector<Tuning>& tunings() {
  static const std::vector<Tuning> all{
      make("Guitar", "Standard", "E2 A2 D3 G3 B3 E4"),
      make("Guitar", "Half step down", "Eb2 Ab2 Db3 Gb3 Bb3 Eb4"),
      make("Guitar", "Whole step down", "D2 G2 C3 F3 A3 D4"),
      make("Guitar", "Drop D", "D2 A2 D3 G3 B3 E4"),
      make("Guitar", "Drop C#", "C#2 G#2 C#3 F#3 A#3 D#4"),
      make("Guitar", "Drop C", "C2 G2 C3 F3 A3 D4"),
      make("Guitar", "Drop B", "B1 F#2 B2 E3 G#3 C#4"),
      make("Guitar", "DADGAD", "D2 A2 D3 G3 A3 D4"),
      make("Guitar", "Open D", "D2 A2 D3 F#3 A3 D4"),
      make("Guitar", "Open E", "E2 B2 E3 G#3 B3 E4"),
      make("Guitar", "Open G", "D2 G2 D3 G3 B3 D4"),
      make("Guitar", "Open A", "E2 A2 E3 A3 C#4 E4"),
      make("7-string guitar", "7-string standard", "B1 E2 A2 D3 G3 B3 E4"),
      make("7-string guitar", "7-string drop A", "A1 E2 A2 D3 G3 B3 E4"),
      make("Bass", "Bass standard", "E1 A1 D2 G2"),
      make("Bass", "Bass drop D", "D1 A1 D2 G2"),
      make("Bass", "5-string bass", "B0 E1 A1 D2 G2"),
      make("Other", "Ukulele", "G4 C4 E4 A4"),
      make("Other", "Any note", ""),
  };
  return all;
}

const Tuning& findTuning(std::string_view name) {
  const auto found = std::ranges::find(tunings(), name, &Tuning::name);
  return found != tunings().end() ? *found : tunings().front();
}

}  // namespace amp
