// The effect language: what scripts calculate, what they complain about, and that
// nothing in them can stall or crash the audio. Also runs every example.
//
//     script_test <folder with the example pedals>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <memory>
#include <numbers>
#include <random>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#include "engine/engine.h"
#include "script/program.h"
#include "script/script_folder.h"
#include "script/script_pedal.h"
#include "text/print.h"

namespace {

using amp::script::ScriptPedal;

constexpr double sampleRate = 48000.0;
int failures = 0;

void fail(int line, const std::string& message) {
  amp::println("  FAILED line {}: {}", line, message);
  failures++;
}
#define CHECK(condition) \
  do {                   \
    if (!(condition)) fail(__LINE__, #condition); \
  } while (false)

// A script's pedal, switched on and fully faded in. Fading in runs the script on
// silence for a while, so state doesn't start at the beginning.
std::shared_ptr<ScriptPedal> load(std::string_view source) {
  auto pedal = std::make_shared<ScriptPedal>("test", amp::script::compile(source, sampleRate));
  pedal->prepare(sampleRate);
  pedal->setEnabled(true);
  std::vector<float> silence(9600);
  pedal->process(silence.data(), silence.size());
  return pedal;
}

std::vector<float> through(amp::Pedal& pedal, std::vector<float> samples) {
  pedal.process(samples.data(), samples.size());
  return samples;
}

// What process(x) returns for one x.
float result(std::string_view source, float x = 0.0f) {
  return through(*load(source), {x})[0];
}

void checkResult(int line, const std::string& source, double expected, float x = 0.0f) {
  try {
    const float actual = result(source, x);
    if (!(std::abs(actual - expected) < 1e-5)) {
      fail(line, std::format("got {}, expected {} from:\n{}", actual, expected, source));
    }
  } catch (const amp::script::Error& error) {
    fail(line, std::format("line {}: {}\n{}", error.line, error.what(), source));
  }
}
#define RESULT(source, ...) checkResult(__LINE__, source, __VA_ARGS__)
#define VALUE(expression, ...) \
  checkResult(__LINE__, "def process(x):\n    return " expression "\n", __VA_ARGS__)

void checkError(int line, std::string_view source, int errorLine, std::string_view part) {
  try {
    (void)amp::script::compile(source, sampleRate);
    fail(line, std::format("no error from:\n{}", source));
  } catch (const amp::script::Error& error) {
    if (error.line != errorLine || !std::string_view(error.what()).contains(part)) {
      fail(line, std::format("got line {}: {}", error.line, error.what()));
    }
  }
}
#define ERROR(source, ...) checkError(__LINE__, source, __VA_ARGS__)

// ---------------------------------------------------------------------------

void calculatesLikePython() {
  VALUE("1 + 2 * 3 - 4 / 8", 6.5);
  VALUE("(1 + 2) * x", 1.5, 0.5f);
  VALUE("-x ** 2", -0.25, 0.5f);
  VALUE("2 ** -1", 0.5);
  VALUE("2 ** x ** 2", std::pow(2.0, 0.25), 0.5f);
  VALUE("x - 1 - 2", -2.5, 0.5f);
  // Python rounds down where C++ rounds towards zero.
  VALUE("(x - 8) % 3", 2.0, 1.0f);
  VALUE("(x - 8) // 3", -3.0, 1.0f);
  VALUE("-7 % 3", 2.0);
  VALUE("x > 0.4 and x < 0.6", 1.0, 0.5f);
  VALUE("not x", 1.0, 0.0f);
  VALUE("not x == 1", 1.0, 0.5f);
  VALUE("x or 3", 3.0, 0.0f);
  VALUE("x and 3", 3.0, 0.5f);
  VALUE("x and 3", 0.0, 0.0f);
  VALUE("1 if x > 0 else 2 if x < 0 else 3", 1.0, 0.5f);
  VALUE("1 if x > 0 else 2 if x < 0 else 3", 2.0, -0.5f);
  VALUE("1 if x > 0 else 2 if x < 0 else 3", 3.0, 0.0f);
  VALUE("(x >= 0.5) + (x <= 0.5) + (x != 0.5) + (x == 0.5)", 3.0, 0.5f);
  VALUE("min(3, x, 2) + max(x, 1, 0.2)", 1.5, 0.5f);
  VALUE("clip(x * 10, -1, 1)", -1.0, -0.5f);
  VALUE("(from_db(x) + to_db(10)) / 10", 2.1);
  VALUE("sin(pi * x)", 1.0, 0.5f);
  VALUE("True + False + .5 + 1e-1", 1.6);
  VALUE("sample_rate / 48000", 1.0);
  VALUE("(1 +\n        2)  # comment", 3.0);
}

void runsStatements() {
  RESULT("def process(x):\n  if x > 0.5: return 1\n  elif x > 0:\n    return 2\n  else:\n    return 3", 2.0, 0.25f);
  RESULT("def process(x):\n  y = 1\n  if x > 0.5:\n    y = 2\n    y += 3\n  y *= 2\n  return y", 2.0, 0.25f);
  RESULT("def process(x):\n  y = 1\n  if x > 0.5:\n    y = 2\n    y += 3\n  y *= 2\n  return y - 4", 6.0, 0.75f);
  RESULT("n = 4\ndef process(x):\n  y = 0\n  for i in range(n):\n    y += i * x\n  return y", 3.0, 0.5f);
  RESULT("def process(x):\n  y = 0\n  for i in range(5, 0, -2):\n    y = y * 2 + i\n  return y / 10", 2.7);
  RESULT("def process(x):\n  for i in range(5):\n    if i * 0.25 > x: return i\n  return 9", 3.0, 0.5f);
  // Windows line endings, tabs, blank lines and comments at odd indentations
  RESULT("def process(x):\r\n\ty = 1\r\n\r\n# note\r\n\treturn y\r\n", 1.0);
  RESULT("\xEF\xBB\xBF# a comment\n\n\ndef process(x):\n    return 1", 1.0);
}

void callsFunctions() {
  RESULT("def process(x):\n  return twice(y=x, z=1) + twice(1, 1)\ndef twice(y, z):\n  y *= 2\n  return y + z", 5.0, 0.5f);
  RESULT("def half(x):\n  if x > 0: return x / 2\n  return 0\ndef process(x):\n  return half(half(x))", 0.125, 0.5f);
  // A variable read before a call that changes it keeps the value it had.
  RESULT("n = 0\ndef bump():\n  n = 5\n  return 1\ndef process(x):\n  n = 2\n  return n + bump()", 3.0);
  RESULT("n = 0\ndef bump():\n  n = 5\ndef process(x):\n  n = 2\n  bump()\n  return n", 5.0);
}

void remembers() {
  auto counter = load("n = 0\ndef process(x):\n    n += 1\n    return n / 100000\n");
  const auto counted = through(*counter, std::vector<float>(3));
  CHECK(std::abs(counted[2] - counted[0] - 2e-5f) < 1e-8f);

  // Switching off and on starts over.
  counter->setEnabled(false);
  through(*counter, std::vector<float>(9600));
  counter->setEnabled(true);
  CHECK(through(*counter, std::vector<float>(9600)).back() < 0.0961f);

  // Two uses of the same filter don't share their memory.
  auto twice = load("def process(x):\n    return lowpass(x, 500) - lowpass(x, 500)");
  auto once = load("def process(x):\n    return lowpass(x, 500)");
  std::vector<float> step(100, 1.0f);
  CHECK(through(*twice, step).back() == 0.0f);
  CHECK(through(*once, step).back() > 0.5f);
}

void delayLinesKeepTime() {
  auto pedal = load("line = delay_line(100)\ndef process(x):\n    y = line.read(10)\n    line.write(x)\n    return y");
  std::vector<float> impulse(4800);
  impulse[0] = 1.0f;
  auto output = through(*pedal, impulse);
  CHECK(output[480] > 0.999f);
  CHECK(std::abs(output[479]) < 1e-6f && std::abs(output[481]) < 1e-6f);

  // Asking for more than it holds gives the most it holds, not old memory.
  pedal = load("line = delay_line(10)\ndef process(x):\n    y = line.read(9999)\n    line.write(x)\n    return y");
  output = through(*pedal, impulse);
  CHECK(output[480] > 0.999f);

  // Not writing leaves silence, not the sound from one round ago.
  pedal = load("line = delay_line(10)\ndef process(x):\n    y = line.read(5)\n    if x > 0: line.write(x)\n    return y");
  output = through(*pedal, impulse);
  CHECK(output[240] > 0.999f);
  for (std::size_t i = 241; i < output.size(); i++) CHECK(output[i] == 0.0f);
}

void soundsRight() {
  const auto tone = [](double frequency) {
    std::vector<float> samples(48000);
    for (std::size_t i = 0; i < samples.size(); i++) {
      samples[i] = static_cast<float>(
          std::sin(2.0 * std::numbers::pi * frequency * static_cast<double>(i) / sampleRate));
    }
    return samples;
  };
  const auto levelDb = [&](std::string_view source, double frequency) {
    const auto output = through(*load(source), tone(frequency));
    float peak = 0.0f;
    for (std::size_t i = 24000; i < output.size(); i++) peak = std::max(peak, std::abs(output[i]));
    return amp::gainToDb(peak);
  };
  CHECK(std::abs(levelDb("def process(x):\n  return lowpass(x, 1000)", 1000) + 3.0f) < 0.1f);
  CHECK(std::abs(levelDb("def process(x):\n  return lowpass(x, 1000)", 100)) < 0.1f);
  CHECK(std::abs(levelDb("def process(x):\n  return highpass(x, 1000)", 100) + 40.0f) < 0.5f);
  CHECK(std::abs(levelDb("def process(x):\n  return bandpass(x, 1000, resonance=5)", 1000)) < 0.1f);
  CHECK(std::abs(levelDb("def process(x):\n  return lowpass(x / 10, 1000, 10)", 1000)) < 0.2f);

  // Upward zero crossings of a 100 Hz oscillator in one second
  const auto wave = through(*load("def process(x):\n  return sine(100)"), std::vector<float>(48000));
  int crossings = 0;
  for (std::size_t i = 1; i < wave.size(); i++) crossings += wave[i - 1] < 0.0f && wave[i] >= 0.0f;
  CHECK(crossings >= 99 && crossings <= 101);
}

void explainsMistakes() {
  const std::string ok = "def process(x):\n    return x\n";
  ERROR("", 1, "needs a function");
  ERROR("def process():\n    return 1", 1, "exactly one value");
  ERROR("feedback = 1\ndef process(x):\n    return x * fedback", 3, "did you mean \"feedback\"");
  ERROR("def process(x):\n    return lowpas(x, 100)", 2, "did you mean \"lowpass\"");
  ERROR("def process(x):\n    y = 1\n    x * 2\n    return x", 3, "doesn't use it");
  ERROR("def process(x):\n    if x > 0:\n        y = 1\n    return y", 4, "add \"y = 0\" at the top");
  ERROR("def process(x):\n    if x > 0:\n        return 1", 1, "without a \"return\"");
  ERROR("def process(x):\n    return 1\n    y = 2", 3, "never reached");
  ERROR("def process(x):\n    while x > 1:\n        x -= 1\n    return x", 2, "for i in range");
  ERROR("import math\n" + ok, 1, "already available");
  ERROR("def process(x):\n    global y\n    return x", 2, "isn't needed");
  ERROR("def process(x):\n    print(x)\n    return x", 2, "stall the sound");
  ERROR("def process(x):\n    y = [1, 2]\n    return x", 2, "no lists");
  ERROR("def process(x):\nreturn x", 2, "must be indented");
  ERROR("def process(x):\n    y = 1\n  return x", 3, "indentation");
  ERROR("def process(x)\n    return x", 1, "expected \":\"");
  ERROR("def process(x):\n    return (x + 1", 2, "to close the parenthesis");
  ERROR("def process(x):\n    if x = 1:\n        return 1\n    return x", 2, "use \"==\"");
  ERROR("def process(x):\n    return 0 < x < 1", 2, "two values at a time");
  ERROR("def process(x):\n    return x $ 2", 2, "\"$\" means nothing");
  ERROR("def process(x):\n    return lowpass(x)", 2, "also needs \"cutoff\"");
  ERROR("def process(x):\n    return lowpass(x, 100, q=3)", 2, "nothing called \"q\"");
  ERROR("def process(x):\n    return abs(x, 1)", 2, "takes 1 value");
  ERROR("def process(x):\n    return pi(2)", 2, "is a value, not a function");
  ERROR("def process(x):\n    return tanh", 2, "needs parentheses");
  ERROR("def f(x):\n    return f(x)\n" + ok, 2, "can't call itself");
  ERROR("def a(x):\n    return b(x)\ndef b(x):\n    return a(x)\n" + ok, 4, "can't call itself");
  ERROR("def tanh(x):\n    return x\n" + ok, 1, "already built in");
  ERROR("def unused(x):\n    return z\n" + ok, 2, "\"z\" hasn't been given a value");
  ERROR("g = knob(5, 1)\n" + ok, 1, "larger than its min");
  ERROR("g = knob(0, 1, default=3)\n" + ok, 1, "between its min and max");
  ERROR("g = knob(0, 1, log=True)\n" + ok, 1, "min above 0");
  ERROR("g = knob(0, 1, unit=5)\n" + ok, 1, "unit is text");
  ERROR("g = knob(0, 1, unit=\"%n\")\n" + ok, 1, "no \"%\"");
  ERROR("g = knob(0, 1) * 2\n" + ok, 1, "stand alone");
  ERROR("g = knob(0, 1)\nh = g * 2\n" + ok, 2, "can change while playing");
  ERROR("g = knob(0, 1)\ndef process(x):\n    g = 1\n    return x", 1, "no function may give it");
  ERROR("def process(x):\n    g = knob(0, 1)\n    return x", 2, "at the top of the file");
  ERROR("s = sine(5)\n" + ok, 1, "only inside a function");
  ERROR("d = delay_line(99999)\n" + ok, 1, "at most 10000 ms");
  ERROR("d = delay_line(100)\ndef process(x):\n    return d", 3, "d.read(ms)");
  ERROR("d = delay_line(100)\ndef process(x):\n    return d.get(1)", 3, "no .get()");
  ERROR("d = delay_line(100)\ndef process(x):\n    return d.write(1)", 3, "doesn't give a value");
  ERROR("def process(x):\n    for i in range(x):\n        x += 1\n    return x", 2, "can change while playing");
  ERROR("def process(x):\n    for i in range(0.5):\n        x += 1\n    return x", 2, "whole numbers");
  ERROR("def process(x):\n    for i in range(3):\n        i = 2\n    return x", 3, "counts the loop");
  ERROR("a = 1 / 0\n" + ok, 1, "doesn't come out as a number");
  ERROR("x + 1\n" + ok, 1, "name = value");
}

void refusesTooMuchWork() {
  ERROR("def process(x):\n    for i in range(1000):\n        x = tanh(x)\n    return x", 1, "too much work");
  ERROR("def process(x):\n    for i in range(1000000):\n        x += 1\n    return x", 3, "too large");
  // Loops around nothing cost nothing to run, but compiling them must end as well.
  ERROR("def process(x):\n  for i in range(1000000):\n    for j in range(1000000):\n      pass\n  return x", 4, "too large");
  ERROR("def process(x):\n    return " + std::string(5000, '(') + "x" + std::string(5000, ')'), 2, "nested too deeply");
  ERROR("def process(x):\n    return " + std::string(50000, '-') + "x", 2, "nested too deeply");
  std::string longSum = "def process(x):\n    return x";
  for (int i = 0; i < 20000; i++) longSum += " + x";
  ERROR(longSum, 2, "too long");
  // Functions that double the work of the one before
  std::string doubling = "def f0(x):\n    return x + 1\n";
  for (int i = 1; i < 18; i++) {
    doubling += std::format("def f{0}(x):\n    return f{1}(f{1}(x))\n", i, i - 1);
  }
  try {
    (void)amp::script::compile(doubling + "def process(x):\n    return f17(x)\n", sampleRate);
    CHECK(!"should have been refused");
  } catch (const amp::script::Error&) {
  }
}

void containsBadNumbers() {
  for (const std::string_view source :
       {"def process(x):\n    return x / 0", "def process(x):\n    return log(x - 10)",
        "y = 1\ndef process(x):\n    y = y * 10\n    return y * x",
        "d = delay_line(10)\ndef process(x):\n    d.write(1 / x)\n    return d.read(1) - d.read(2)",
        "def process(x):\n    return lowpass(x, 100 / 0 * 0) / 0"}) {
    auto pedal = load(source);
    const auto output = through(*pedal, std::vector<float>(48000, 0.5f));
    for (const float y : output) {
      if (!std::isfinite(y)) {
        fail(__LINE__, std::string(source));
        break;
      }
    }
    CHECK(pedal->hasFailed());
    CHECK(output.back() == 0.5f);  // lets the input through
  }
  // Strange values that are only used inside don't break anything.
  auto pedal = load("d = delay_line(10)\ndef process(x):\n    d.write(x)\n    y = d.read(0 / x) + d.read(-5) + d.read(1 / x)\n    return lowpass(x, 0 / x, 0 / x) * 0 + lowpass(x, -5, -5) * 0 + y * 0 + 0.25");
  CHECK(through(*pedal, std::vector<float>(10)).back() == 0.25f);
  // Much too loud is cut down before the next pedal gets it.
  CHECK(result("def process(x):\n    return 1e30") == 8.0f);
}

// Random damage to a real script: any error is fine, crashing or hanging isn't.
void survivesGarbage(const std::vector<std::string>& examples) {
  std::minstd_rand random(3);
  const std::string_view pieces[] = {"(", ")", ":", "\n", "    ", "def ", "return ", "if ", "for i in range(",
                                     "=", "x", "1", "**", "\"", ".", ",", "else", "\t", "knob(", "process",
                                     "-", "\xff", "line", "9e999", "%"};
  int compiled = 0;
  for (int i = 0; i < 3000; i++) {
    std::string source = examples[random() % examples.size()];
    for (unsigned n = 1 + random() % 4; n > 0; n--) {
      const std::size_t at = random() % source.size();
      if (random() % 2) {
        source.erase(at, 1 + random() % 8);
      } else {
        source.insert(at, pieces[random() % std::size(pieces)]);
      }
      if (source.empty()) source = " ";
    }
    try {
      ScriptPedal pedal("garbage", amp::script::compile(source, sampleRate));
      pedal.prepare(sampleRate);
      pedal.setEnabled(true);
      std::vector<float> samples(64, 0.5f);
      pedal.process(samples.data(), samples.size());
      for (const float y : samples) CHECK(std::isfinite(y));
      compiled++;
    } catch (const amp::script::Error&) {
    }
  }
  amp::println("  {} of 3000 damaged scripts still compiled", compiled);
}

void isFastEnough() {
  // About as much as a script is allowed to do.
  auto pedal = load("def process(x):\n    for i in range(98):\n        x = x * 0.5 + tanh(x + i) - lowpass(x, 1000)\n    return x");
  std::vector<float> samples(48000);
  for (std::size_t i = 0; i < samples.size(); i++) samples[i] = static_cast<float>(std::sin(0.01 * static_cast<double>(i)));
  const auto begin = std::chrono::steady_clock::now();
  pedal->process(samples.data(), samples.size());
  const std::chrono::duration<double> elapsed = std::chrono::steady_clock::now() - begin;
  amp::println("  the heaviest script allowed: {:.1f}% of real time", 100.0 * elapsed.count());
  CHECK(elapsed.count() < 0.5);
}

// ---------------------------------------------------------------------------

void write(const std::filesystem::path& path, std::string_view text) {
  std::ofstream(path, std::ios::binary) << text;
}

void followsTheFolder() {
  const auto folder = std::filesystem::temp_directory_path() / "amp_playground_script_test";
  std::filesystem::remove_all(folder);

  amp::Engine engine;
  engine.prepare(sampleRate);
  engine.setMuted(false);
  amp::PedalChain& chain = engine.chain();
  const std::size_t builtIn = chain.size();
  amp::script::ScriptFolder scripts(folder, chain, sampleRate);
  const auto output = [&] {
    std::vector<float> samples(9600, 0.1f);
    for (std::size_t i = 0; i < samples.size(); i += 64) {
      engine.process(samples.data() + i, samples.data() + i, 64);
      chain.collectGarbage();
    }
    return samples.back();
  };

  scripts.scan();
  CHECK(!scripts.exists() && chain.size() == builtIn);

  std::filesystem::create_directory(folder);
  write(folder / "notes.txt", "not a pedal");
  write(folder / "gain.pedal", "g = knob(0, 4, default=2)\nh = knob(0, 1, default=0)\ndef process(x):\n    return x * g");
  scripts.scan();
  CHECK(scripts.exists() && scripts.problems().empty());
  CHECK(scripts.names() == std::vector<std::string>{"gain"});
  CHECK(chain.size() == builtIn);  // into the library, not onto the board
  CHECK(!scripts.create("nope"));
  chain.insert(builtIn, scripts.create("gain"));
  CHECK(chain.at(builtIn).type() == "script:gain");
  CHECK(std::abs(output() - 0.1f) < 1e-4f);  // new pedals start switched off
  chain.at(builtIn).setEnabled(true);
  CHECK(std::abs(output() - 0.2f) < 1e-4f);

  // Saving a change keeps the switch, the slot and knobs that were turned.
  chain.at(builtIn).setKnob(0, 3.0f);
  chain.move(builtIn, 0);
  chain.insert(1, scripts.create("gain"));  // a second copy, switched off
  write(folder / "gain.pedal", "g = knob(0, 4, default=2)\nh = knob(0, 1, default=0.5)\ndef process(x):\n    return x * g + h\n");
  scripts.scan();
  CHECK(chain.size() == builtIn + 2 && chain.at(0).name() == "gain" && chain.at(0).isEnabled());
  CHECK(!chain.at(1).isEnabled() && std::abs(chain.at(1).knob(1) - 0.5f) < 1e-4f);
  chain.remove(1);
  CHECK(std::abs(output() - 0.8f) < 1e-3f);

  // A mistake is reported, and the last good version plays on.
  write(folder / "gain.pedal", "def process(x):\n    return y");
  scripts.scan();
  CHECK(scripts.problems().size() == 1 && scripts.problems()[0].line == 2);
  CHECK(scripts.problems()[0].file == "gain.pedal");
  CHECK(std::abs(output() - 0.8f) < 1e-3f);
  write(folder / "gain.pedal", "def process(x):\n    return x * 5\n\n");
  scripts.scan();
  CHECK(scripts.problems().empty());
  CHECK(std::abs(output() - 0.5f) < 1e-3f);

  // An editor that deletes the file and writes a new one doesn't lose the pedal,
  std::filesystem::remove(folder / "gain.pedal");
  scripts.scan();
  CHECK(scripts.names().size() == 1);
  write(folder / "gain.pedal", "def process(x):\n    return x * 4\n\n\n");
  scripts.scan();
  CHECK(chain.at(0).isEnabled());
  CHECK(std::abs(output() - 0.4f) < 1e-3f);

  // but really deleting it takes it out of the library. What's on the board stays.
  std::filesystem::remove(folder / "gain.pedal");
  std::this_thread::sleep_for(std::chrono::milliseconds(1100));
  scripts.scan();
  CHECK(scripts.names().empty());
  CHECK(std::abs(output() - 0.4f) < 1e-3f);

  std::filesystem::remove_all(folder);
}

// Pedals coming and going on one thread while another one plays them.
void replacesPedalsWhilePlaying() {
  amp::Engine engine;
  engine.prepare(sampleRate);
  engine.setMuted(false);
  std::atomic<bool> stop{false};
  std::atomic<bool> sound{true};
  std::jthread audio([&] {
    std::vector<float> block(64);
    while (!stop) {
      std::ranges::fill(block, 0.5f);
      engine.process(block.data(), block.data(), block.size());
      for (const float y : block) sound = sound && std::isfinite(y) && std::abs(y) < 1.0f;
    }
  });

  amp::PedalChain& chain = engine.chain();
  const auto make = [](int i) {
    auto pedal = std::make_shared<ScriptPedal>(
        "p", amp::script::compile(std::format("d = delay_line(50)\ndef process(x):\n    d.write(x)\n    return x * 0.{} + 0.1 * d.read(20)", 1 + i % 9), sampleRate));
    pedal->setEnabled(true);
    return pedal;
  };
  std::minstd_rand random(5);
  for (int i = 0; i < 600; i++) {
    switch (random() % 4) {
      case 0: if (chain.size() < 12) chain.insert(random() % (chain.size() + 1), make(i)); break;
      case 1: chain.replace(random() % chain.size(), make(i)); break;
      case 2: if (chain.size() > 2) chain.remove(random() % chain.size()); break;
      default: chain.move(random() % chain.size(), random() % chain.size());
    }
    if (i % 3 == 0) std::this_thread::sleep_for(std::chrono::microseconds(200));
    chain.collectGarbage();
  }
  stop = true;
  audio.join();
  CHECK(sound);
}

std::vector<std::string> readExamples(const std::filesystem::path& folder) {
  std::vector<std::string> examples;
  for (const auto& entry : std::filesystem::directory_iterator(folder)) {
    if (entry.path().extension() != ".pedal") continue;
    std::ifstream stream(entry.path(), std::ios::binary);
    examples.emplace_back(std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>());
    const std::string name = entry.path().filename().string();
    try {
      auto pedal = load(examples.back());
      // A plucked A at a healthy level, two seconds of it
      std::vector<float> note(96000);
      for (std::size_t i = 0; i < note.size(); i++) {
        const double t = static_cast<double>(i) / sampleRate;
        note[i] = static_cast<float>(0.4 * std::exp(-2.0 * t) * std::sin(2.0 * std::numbers::pi * 110.0 * t));
      }
      const auto output = through(*pedal, note);
      float peak = 0.0f;
      double difference = 0.0;
      for (std::size_t i = 0; i < note.size(); i++) {
        peak = std::max(peak, std::abs(output[i]));
        difference = std::max<double>(difference, std::abs(output[i] - note[i]));
      }
      amp::println("  {:<16} cost {:>4}, peaks at {:>5.1f} dB", name,
                   amp::script::compile(examples.back(), sampleRate).cost, amp::gainToDb(peak));
      CHECK(!pedal->hasFailed());
      CHECK(peak > 0.05f && peak < 1.0f);
      CHECK(difference > 0.05);  // it does something
    } catch (const amp::script::Error& error) {
      fail(__LINE__, std::format("{}, line {}: {}", name, error.line, error.what()));
    }
  }
  return examples;
}

// How far a steady note goes up and down, in cents.
std::pair<double, double> bend(const std::filesystem::path& folder, float speed, float cents,
                               float drift) {
  std::ifstream stream(folder / "vibrato.pedal", std::ios::binary);
  const std::string source{std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>()};
  auto pedal = load(source);
  pedal->setKnob(0, speed);
  pedal->setKnob(1, cents);
  pedal->setKnob(2, drift);
  through(*pedal, std::vector<float>(48000));  // until the knobs have arrived

  constexpr double played = 1000.0;
  std::vector<float> note(20 * 48000);
  for (std::size_t i = 0; i < note.size(); i++) {
    const double t = static_cast<double>(i) / sampleRate;
    note[i] = static_cast<float>(0.5 * std::sin(2.0 * std::numbers::pi * played * t));
  }
  const auto output = through(*pedal, note);

  // The time that 20 waves take, from where they cross zero on the way up.
  std::vector<double> crossings;
  for (std::size_t i = 9600; i < output.size(); i++) {
    const float before = output[i - 1];
    if (before < 0.0f && output[i] >= 0.0f) {
      crossings.push_back(static_cast<double>(i) - output[i] / (output[i] - before));
    }
  }
  double lowest = 0.0;
  double highest = 0.0;
  for (std::size_t i = 20; i < crossings.size(); i++) {
    const double heard = 20.0 * sampleRate / (crossings[i] - crossings[i - 20]);
    lowest = std::min(lowest, 1200.0 * std::log2(heard / played));
    highest = std::max(highest, 1200.0 * std::log2(heard / played));
  }
  return {lowest, highest};
}

void vibratoBendsAsFarAsItSays(const std::filesystem::path& folder) {
  for (const float speed : {0.3f, 3.0f, 6.0f}) {
    for (const float cents : {10.0f, 25.0f, 100.0f}) {
      const auto [down, up] = bend(folder, speed, cents, 0.0f);
      // As much slower as faster is a little more in cents, so it goes further down.
      if (std::abs(up - cents) > 0.08 * cents || std::abs(down + cents) > 0.08 * cents) {
        fail(__LINE__, std::format("{} Hz, {} cents: {:.1f} to {:.1f}", speed, cents, down, up));
      }
    }
  }
  const auto [down, up] = bend(folder, 3.0f, 0.0f, 30.0f);
  CHECK(up > 15.0 && up < 31.0 && down < -15.0 && down > -31.0);
}

}  // namespace

int main(int argc, char* argv[]) {
  if (argc != 2) {
    amp::println(stderr, "usage: script_test <folder with the example pedals>");
    return EXIT_FAILURE;
  }
  const auto test = [](const char* name, auto&& body) {
    amp::println("{}", name);
    try {
      body();
    } catch (const amp::script::Error& error) {
      fail(0, std::format("unexpected error in line {}: {}", error.line, error.what()));
    }
  };
  test("calculates like Python", calculatesLikePython);
  test("runs statements", runsStatements);
  test("calls functions", callsFunctions);
  test("remembers", remembers);
  test("delay lines keep time", delayLinesKeepTime);
  test("sounds right", soundsRight);
  test("explains mistakes", explainsMistakes);
  test("refuses too much work", refusesTooMuchWork);
  test("contains bad numbers", containsBadNumbers);
  test("is fast enough", isFastEnough);
  test("follows the folder", followsTheFolder);
  test("replaces pedals while playing", replacesPedalsWhilePlaying);
  std::vector<std::string> examples;
  test("examples work", [&] { examples = readExamples(argv[1]); });
  CHECK(!examples.empty());
  test("vibrato bends as far as it says", [&] { vibratoBendsAsFarAsItSays(argv[1]); });
  if (!examples.empty()) test("survives garbage", [&] { survivesGarbage(examples); });

  if (failures) {
    amp::println("\n{} check(s) failed", failures);
    return EXIT_FAILURE;
  }
  amp::println("\nall passed");
  return EXIT_SUCCESS;
}
