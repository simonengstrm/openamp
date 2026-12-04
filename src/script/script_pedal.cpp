#include "script_pedal.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>

namespace amp::script {

namespace {

// Far beyond full scale; keeps one bad pedal from upsetting the ones after it.
constexpr float maxOutput = 8.0f;

}  // namespace

ScriptPedal::ScriptPedal(const std::string& name, Program program)
    : Pedal("script:" + name, name, program.knobs), program_(std::move(program)) {}

void ScriptPedal::onPrepare() {
  registers_.resize(program_.registers.size());
  units_.resize(program_.unitCount);
  lines_.resize(program_.delayLineMs.size());
  for (std::size_t i = 0; i < lines_.size(); i++) {
    lines_[i].maxDelay = 0.001 * program_.delayLineMs[i] * sampleRate();
    // Room for the current sample and for interpolating past the longest delay.
    lines_[i].samples.resize(static_cast<std::size_t>(std::ceil(lines_[i].maxDelay)) + 3);
  }
}

void ScriptPedal::reset() noexcept {
  std::ranges::copy(program_.registers, registers_.begin());
  std::ranges::fill(units_, Unit{});
  for (DelayLine& line : lines_) {
    std::ranges::fill(line.samples, 0.0f);
    line.position = 0;
  }
  failed_.store(false, std::memory_order_relaxed);
}

float ScriptPedal::tick(float x) noexcept {
  if (hasFailed()) return x;

  for (std::size_t i = 0; i < program_.knobRegisters.size(); i++) {
    registers_[program_.knobRegisters[i]] = value(i);
  }
  registers_[program_.input] = x;
  run();

  for (DelayLine& line : lines_) {
    line.position = line.position + 1 == line.samples.size() ? 0 : line.position + 1;
    line.samples[line.position] = 0.0f;
  }

  const auto output = static_cast<float>(registers_[program_.output]);
  if (!std::isfinite(output)) {
    failed_.store(true, std::memory_order_relaxed);
    return x;
  }
  return std::clamp(output, -maxOutput, maxOutput);
}

void ScriptPedal::run() noexcept {
  double* const r = registers_.data();
  const Instruction* const code = program_.code.data();
  const std::size_t size = program_.code.size();
  const PureFunction* const functions = pureFunctions().data();

  for (std::size_t at = 0; at < size;) {
    const Instruction& i = code[at++];
    switch (i.op) {
      case Op::move: r[i.target] = r[i.a]; break;
      case Op::add: r[i.target] = r[i.a] + r[i.b]; break;
      case Op::subtract: r[i.target] = r[i.a] - r[i.b]; break;
      case Op::multiply: r[i.target] = r[i.a] * r[i.b]; break;
      case Op::divide: r[i.target] = r[i.a] / r[i.b]; break;
      case Op::floorDivide: r[i.target] = std::floor(r[i.a] / r[i.b]); break;
      case Op::modulo: r[i.target] = r[i.a] - std::floor(r[i.a] / r[i.b]) * r[i.b]; break;
      case Op::power: r[i.target] = std::pow(r[i.a], r[i.b]); break;
      case Op::less: r[i.target] = r[i.a] < r[i.b]; break;
      case Op::lessEqual: r[i.target] = r[i.a] <= r[i.b]; break;
      case Op::equal: r[i.target] = r[i.a] == r[i.b]; break;
      case Op::notEqual: r[i.target] = r[i.a] != r[i.b]; break;
      case Op::negate: r[i.target] = -r[i.a]; break;
      case Op::logicalNot: r[i.target] = r[i.a] == 0.0; break;

      case Op::jump: at = i.extra; break;
      case Op::jumpIfFalse:
        if (r[i.a] == 0.0) at = i.extra;
        break;
      case Op::jumpIfTrue:
        if (r[i.a] != 0.0) at = i.extra;
        break;

      case Op::call: r[i.target] = functions[i.extra].apply(r[i.a], r[i.b], r[i.c]); break;
      case Op::read: r[i.target] = read(lines_[i.extra], 0.001 * r[i.a] * sampleRate()); break;
      case Op::write: {
        DelayLine& line = lines_[i.extra];
        line.samples[line.position] = static_cast<float>(r[i.a]);
        break;
      }

      case Op::lowpass:
      case Op::highpass:
      case Op::bandpass:
        r[i.target] = filter(i.op, units_[i.extra], r[i.a], r[i.b], r[i.c]);
        break;
      case Op::sine: {
        double& phase = units_[i.extra].state1;
        r[i.target] = std::sin(2.0 * std::numbers::pi * phase);
        phase += r[i.a] / sampleRate();
        phase -= std::floor(phase);
        break;
      }
      case Op::noise:
        random_ = random_ * 1664525u + 1013904223u;
        r[i.target] = static_cast<double>(random_) / 2147483648.0 - 1.0;
        break;
    }
  }
}

double ScriptPedal::read(const DelayLine& line, double delay) noexcept {
  // The current sample may not have been written yet, so the shortest delay is
  // one. The order of the arguments makes a delay that isn't a number one, too.
  delay = std::max(1.0, std::min(line.maxDelay, std::max(1.0, delay)));

  const std::size_t size = line.samples.size();
  const auto whole = static_cast<std::size_t>(delay);
  const double fraction = delay - static_cast<double>(whole);
  const std::size_t first =
      line.position >= whole ? line.position - whole : line.position + size - whole;
  const std::size_t second = first == 0 ? size - 1 : first - 1;
  return line.samples[first] + fraction * (line.samples[second] - line.samples[first]);
}

// The same filter as the Filter pedal, see there.
double ScriptPedal::filter(Op op, Unit& unit, double x, double cutoff,
                           double resonance) const noexcept {
  if (cutoff != unit.cutoff) {
    unit.cutoff = cutoff;
    // Limited so that nothing a script passes in can make the filter unstable.
    const double frequency = std::min(std::max(1.0, cutoff), 0.45 * sampleRate());
    unit.coefficient = std::tan(std::numbers::pi * frequency / sampleRate());
  }
  const double g = unit.coefficient;
  const double damping = 1.0 / std::min(std::max(0.1, resonance), 100.0);

  const double band = (unit.state1 + g * (x - unit.state2)) / (1.0 + g * (g + damping));
  const double low = unit.state2 + g * band;
  unit.state1 = 2.0 * band - unit.state1;
  unit.state2 = 2.0 * low - unit.state2;
  if (op == Op::lowpass) return low;
  if (op == Op::bandpass) return damping * band;
  return x - damping * band - low;
}

}  // namespace amp::script
