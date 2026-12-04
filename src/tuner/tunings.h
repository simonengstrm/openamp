#pragma once
#include <string>
#include <string_view>
#include <vector>

namespace amp {

struct Note {
  std::string name;  // "Eb"
  int octave = 0;    // 4 for the one around middle C
  int number = 0;    // as in MIDI: one per semitone, and 69 is the A at 440 Hz
};

Note parseNote(std::string_view text);  // "Eb2"
Note noteFromNumber(int number);

// From a note's number to Hz and back. In between two numbers, 0.01 is a cent.
double frequencyOf(double number);
double numberOf(double frequency);

struct Tuning {
  std::string name;
  std::string group;          // the instrument
  std::vector<Note> strings;  // as they are on the neck; none if any note will do

  std::string notes() const;  // "D A D G B E"
};

const std::vector<Tuning>& tunings();
// The first one if there is none with that name.
const Tuning& findTuning(std::string_view name);

}  // namespace amp
