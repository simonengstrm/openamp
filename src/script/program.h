#pragma once
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

#include "engine/pedal.h"
#include "script/syntax.h"

namespace amp::script {

// Operands are register numbers; `extra` is the jump target, or the index of the
// function, delay line or unit.
enum class Op : std::uint8_t {
  move,
  add,
  subtract,
  multiply,
  divide,
  floorDivide,
  modulo,
  power,
  less,
  lessEqual,
  equal,
  notEqual,
  negate,
  logicalNot,
  // Only ever forwards.
  jump,
  jumpIfFalse,
  jumpIfTrue,
  // One of pureFunctions().
  call,
  // Delay lines.
  read,
  write,
  // These remember something from sample to sample, in a unit.
  lowpass,
  highpass,
  bandpass,
  sine,
  noise,
};

struct Instruction {
  Op op;
  std::uint16_t target = 0;
  std::uint16_t a = 0;
  std::uint16_t b = 0;
  std::uint16_t c = 0;
  std::uint16_t extra = 0;
};

// A compiled script. Since loops are unrolled and functions inlined, running it
// for one sample takes at most code.size() steps, whatever the input.
struct Program {
  std::vector<Instruction> code;
  // Constants, state, knobs and scratch values all live in one array. This is how
  // it starts out; state is what the code leaves in it for the next sample.
  std::vector<double> registers;
  std::vector<KnobSpec> knobs;
  std::vector<std::uint16_t> knobRegisters;
  std::vector<double> delayLineMs;
  std::size_t unitCount = 0;
  std::uint16_t input = 0;
  std::uint16_t output = 0;
  int cost = 0;  // in additions, roughly
};

// The most a script may cost, so that several of them fit into real time.
constexpr int maxCost = 2500;

struct PureFunction {
  std::string_view name;
  int arguments;  // 2 means two or more: min and max
  double (*apply)(double, double, double);
};
const std::vector<PureFunction>& pureFunctions();

// The sample rate is needed because scripts can calculate with it.
Program compile(std::string_view source, double sampleRate);  // throws Error

}  // namespace amp::script
