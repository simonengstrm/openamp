#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <format>
#include <map>
#include <numbers>
#include <optional>
#include <set>
#include <string>
#include <utility>

#include "script/program.h"

namespace amp::script {

const std::vector<PureFunction>& pureFunctions() {
  static const std::vector<PureFunction> functions = {
      {"sin", 1, [](double x, double, double) { return std::sin(x); }},
      {"cos", 1, [](double x, double, double) { return std::cos(x); }},
      {"tan", 1, [](double x, double, double) { return std::tan(x); }},
      {"tanh", 1, [](double x, double, double) { return std::tanh(x); }},
      {"atan", 1, [](double x, double, double) { return std::atan(x); }},
      {"exp", 1, [](double x, double, double) { return std::exp(x); }},
      {"log", 1, [](double x, double, double) { return std::log(x); }},
      {"sqrt", 1, [](double x, double, double) { return std::sqrt(x); }},
      {"abs", 1, [](double x, double, double) { return std::abs(x); }},
      {"floor", 1, [](double x, double, double) { return std::floor(x); }},
      {"ceil", 1, [](double x, double, double) { return std::ceil(x); }},
      {"round", 1, [](double x, double, double) { return std::nearbyint(x); }},
      {"sign", 1, [](double x, double, double) { return x > 0.0 ? 1.0 : x < 0.0 ? -1.0 : 0.0; }},
      {"from_db", 1, [](double x, double, double) { return std::pow(10.0, x / 20.0); }},
      {"to_db", 1, [](double x, double, double) { return 20.0 * std::log10(std::max(x, 1e-6)); }},
      {"min", 2, [](double a, double b, double) { return std::min(a, b); }},
      {"max", 2, [](double a, double b, double) { return std::max(a, b); }},
      {"clip", 3,
       [](double x, double low, double high) { return std::max(low, std::min(x, high)); }},
  };
  return functions;
}

namespace {

constexpr std::size_t maxInstructions = 20000;
constexpr int maxSteps = 1000000;  // of compiling, against loops around empty loops
constexpr std::size_t maxKnobs = 16;
constexpr double maxTotalDelayMs = 10000.0;

int costOf(Op op) {
  switch (op) {
    case Op::call:
    case Op::power:
    case Op::modulo:
    case Op::floorDivide:
    case Op::lowpass:
    case Op::highpass:
    case Op::bandpass:
    case Op::sine: return 10;
    case Op::read: return 5;
    default: return 1;
  }
}

struct Parameter {
  std::string name;
  std::optional<double> fallback = {};
};

struct Unit {
  Op op;
  std::vector<Parameter> parameters;
};

const std::map<std::string, Unit, std::less<>>& units() {
  static const std::vector<Parameter> filter = {
      {"x"}, {"cutoff"}, {"resonance", std::numbers::sqrt2 / 2.0}};
  static const std::map<std::string, Unit, std::less<>> table = {
      {"lowpass", {Op::lowpass, filter}},
      {"highpass", {Op::highpass, filter}},
      {"bandpass", {Op::bandpass, filter}},
      {"sine", {Op::sine, {{"frequency"}}}},
      {"noise", {Op::noise, {}}},
  };
  return table;
}

const PureFunction* findPure(std::string_view name) {
  const auto found = std::ranges::find(pureFunctions(), name, &PureFunction::name);
  return found == pureFunctions().end() ? nullptr : &*found;
}

bool isBuiltIn(std::string_view name) {
  return findPure(name) || units().contains(name) || name == "knob" || name == "delay_line" ||
         name == "range";
}

double arithmetic(std::string_view op, double a, double b) {
  if (op == "+") return a + b;
  if (op == "-") return a - b;
  if (op == "*") return a * b;
  if (op == "/") return a / b;
  if (op == "//") return std::floor(a / b);
  if (op == "%") return a - std::floor(a / b) * b;
  if (op == "**") return std::pow(a, b);
  if (op == "<") return a < b;
  if (op == "<=") return a <= b;
  if (op == ">") return a > b;
  if (op == ">=") return a >= b;
  if (op == "==") return a == b;
  return a != b;
}

int editDistance(std::string_view a, std::string_view b) {
  std::vector<int> row(b.size() + 1);
  for (std::size_t j = 0; j <= b.size(); j++) row[j] = static_cast<int>(j);
  for (std::size_t i = 1; i <= a.size(); i++) {
    int diagonal = row[0];
    row[0] = static_cast<int>(i);
    for (std::size_t j = 1; j <= b.size(); j++) {
      const int above = row[j];
      row[j] = std::min({row[j] + 1, row[j - 1] + 1, diagonal + (a[i - 1] != b[j - 1])});
      diagonal = above;
    }
  }
  return row[b.size()];
}

class Compiler {
 public:
  Compiler(const Module& module, double sampleRate) : module_(module) {
    globals_["pi"] = {Global::Kind::constant, std::numbers::pi};
    globals_["sample_rate"] = {Global::Kind::constant, sampleRate};
  }

  Program run() {
    collectFunctions();
    for (const Stmt& statement : module_.top) topLevel(statement);
    // A number some function changes is state: it keeps its value from one sample
    // to the next. All others can be calculated with right now.
    for (auto& [name, global] : globals_) {
      if (global.kind != Global::Kind::constant || !changed_.contains(name)) continue;
      global.kind = Global::Kind::state;
      global.index = fixed(global.value);
      stateRegisters_.insert(global.index);
    }

    const auto process = functions_.find("process");
    if (process == functions_.end()) {
      throw Error(1, "a pedal needs a function \"def process(x):\" that returns the new sample");
    }
    const Function& function = *process->second;
    if (function.parameters.size() != 1) {
      throw Error(function.line, "process takes exactly one value, the sample: \"def process(x):\"");
    }
    // Every function should be right, not just those that are used so far.
    for (const auto& [name, other] : functions_) check(*other);

    program_.input = scratch();
    program_.output = inlined(function, {program_.input}, true, function.line);
    finish(function.line);
    return std::move(program_);
  }

 private:
  using Register = std::uint16_t;
  // Scratch registers are numbered separately until it's known how many fixed
  // ones there are in front of them.
  static constexpr Register scratchBit = 0x8000;

  struct Global {
    enum class Kind { constant, state, knob, delayLine };
    Kind kind = Kind::constant;
    double value = 0.0;
    Register index = 0;  // register, or number of the delay line
  };

  // One function being compiled into its caller.
  struct Scope {
    const Function* function;
    Register result;
    std::set<std::string> names = {};  // everything local
    std::map<std::string, Register> registers = {};
    std::set<std::string> assigned = {};  // on every path to the current line
    std::map<std::string, double> counters = {};
    std::vector<std::size_t> exits = {};  // jumps to the end of the function
    bool finished = false;                // has returned on every path
  };

  // -------------------------------------------------------------------------
  // Names
  // -------------------------------------------------------------------------
  void collectFunctions() {
    for (const Function& function : module_.functions) {
      if (isBuiltIn(function.name)) {
        throw Error(function.line,
                    std::format("{}() is already built in, pick another name", function.name));
      }
      if (!functions_.emplace(function.name, &function).second) {
        throw Error(function.line, std::format("there are two functions called {}", function.name));
      }
      std::set<std::string> parameters;
      for (const std::string& parameter : function.parameters) {
        if (!parameters.insert(parameter).second) {
          throw Error(function.line, std::format("\"{}\" is in the list twice", parameter));
        }
      }
      std::set<std::string> assigned;
      collectAssigned(function.body, assigned);
      for (const std::string& name : assigned) {
        if (!parameters.contains(name)) changed_.insert(name);
      }
    }
  }

  static void collectAssigned(const std::vector<Stmt>& body, std::set<std::string>& names) {
    for (const Stmt& statement : body) {
      if (statement.kind == Stmt::Kind::assign) names.insert(statement.name);
      collectAssigned(statement.body, names);
      collectAssigned(statement.orElse, names);
    }
  }

  static const Stmt* findAssignment(const std::vector<Stmt>& body, const std::string& name) {
    for (const Stmt& statement : body) {
      if (statement.kind == Stmt::Kind::assign && statement.name == name) return &statement;
      if (const Stmt* found = findAssignment(statement.body, name)) return found;
      if (const Stmt* found = findAssignment(statement.orElse, name)) return found;
    }
    return nullptr;
  }

  [[noreturn]] void unknown(int line, const std::string& name, bool function) const {
    std::string best;
    int bestDistance = std::min(3, static_cast<int>(name.size()) / 2 + 1);
    const auto consider = [&](std::string_view candidate) {
      const int distance = editDistance(name, candidate);
      if (distance < bestDistance) {
        bestDistance = distance;
        best = candidate;
      }
    };
    if (function) {
      for (const auto& entry : functions_) consider(entry.first);
      for (const PureFunction& pure : pureFunctions()) consider(pure.name);
      for (const auto& entry : units()) consider(entry.first);
      consider("knob");
      consider("delay_line");
    } else {
      for (const auto& entry : globals_) consider(entry.first);
      if (!scopes_.empty()) {
        for (const std::string& candidate : scopes_.back()->names) consider(candidate);
        for (const auto& entry : scopes_.back()->counters) consider(entry.first);
      }
    }
    std::string message = function ? std::format("there is no function called {}", name)
                                   : std::format("\"{}\" hasn't been given a value", name);
    if (!best.empty()) message += std::format(", did you mean \"{}\"?", best);
    throw Error(line, message);
  }

  // -------------------------------------------------------------------------
  // The top of the file, which is calculated here and now
  // -------------------------------------------------------------------------
  void topLevel(const Stmt& statement) {
    const Expr& value = *statement.value;
    const bool isKnob = value.kind == Expr::Kind::call && value.text == "knob";
    const bool isLine = value.kind == Expr::Kind::call && value.text == "delay_line";

    if (const auto existing = globals_.find(statement.name); existing != globals_.end()) {
      const bool special = existing->second.kind != Global::Kind::constant;
      if (special || isKnob || isLine) {
        throw Error(statement.line, std::format("\"{}\" already has a value", statement.name));
      }
    }
    if ((isKnob || isLine) && changed_.contains(statement.name)) {
      throw Error(statement.line,
                  std::format("\"{}\" is a {}, so no function may give it a new value",
                              statement.name, isKnob ? "knob" : "delay line"));
    }

    if (isKnob) {
      globals_[statement.name] = knob(statement.name, value);
    } else if (isLine) {
      globals_[statement.name] = delayLine(value);
    } else {
      globals_[statement.name] = {Global::Kind::constant, fixedNumber(value)};
    }
  }

  Global knob(const std::string& name, const Expr& call) {
    const auto arguments =
        bind(call, {{"min"}, {"max"}, {"default", 0.0}, {"unit", 0.0}, {"log", 0.0}});
    KnobSpec spec{.name = name, .min = 0.0f, .max = 0.0f, .initial = 0.0f};
    spec.min = static_cast<float>(fixedNumber(*arguments[0]));
    spec.max = static_cast<float>(fixedNumber(*arguments[1]));
    spec.initial = arguments[2] ? static_cast<float>(fixedNumber(*arguments[2])) : spec.min;
    if (arguments[3]) {
      if (arguments[3]->kind != Expr::Kind::string) {
        throw Error(call.line, "a knob's unit is text, as in unit=\"ms\"");
      }
      spec.unit = arguments[3]->text;
      // It ends up in a printf format.
      if (spec.unit.size() > 8 || spec.unit.contains('%')) {
        throw Error(call.line, "a knob's unit can have up to 8 characters, and no \"%\"");
      }
    }
    spec.logarithmic = arguments[4] && fixedNumber(*arguments[4]) != 0.0;

    if (!std::isfinite(spec.min) || !std::isfinite(spec.max) || spec.min >= spec.max) {
      throw Error(call.line, "a knob's max has to be larger than its min");
    }
    if (!(spec.initial >= spec.min && spec.initial <= spec.max)) {
      throw Error(call.line, "a knob's default has to lie between its min and max");
    }
    if (spec.logarithmic && spec.min <= 0.0f) {
      throw Error(call.line, "a knob with log=True needs a min above 0");
    }
    if (program_.knobs.size() == maxKnobs) {
      throw Error(call.line, std::format("a pedal can have at most {} knobs", maxKnobs));
    }
    const Register index = fixed(spec.initial);
    program_.knobs.push_back(std::move(spec));
    program_.knobRegisters.push_back(index);
    return {Global::Kind::knob, 0.0, index};
  }

  Global delayLine(const Expr& call) {
    const auto arguments = bind(call, {{"max_ms"}});
    const double ms = fixedNumber(*arguments[0]);
    if (!(ms > 0.0)) throw Error(call.line, "a delay line's max_ms has to be above 0");
    totalDelayMs_ += ms;
    if (totalDelayMs_ > maxTotalDelayMs) {
      throw Error(call.line,
                  std::format("a pedal's delay lines can hold at most {:.0f} ms together",
                              maxTotalDelayMs));
    }
    program_.delayLineMs.push_back(ms);
    return {Global::Kind::delayLine, 0.0, static_cast<Register>(program_.delayLineMs.size() - 1)};
  }

  double fixedNumber(const Expr& expr) {
    const auto value = constant(expr);
    if (!value) explainNotConstant(expr);
    if (!std::isfinite(*value)) throw Error(expr.line, "this doesn't come out as a number");
    return *value;
  }

  // The value of an expression if it can't change while the pedal runs.
  std::optional<double> constant(const Expr& expr) {
    step(expr.line);
    switch (expr.kind) {
      case Expr::Kind::number: return expr.number;
      case Expr::Kind::name: {
        if (!scopes_.empty()) {
          const Scope& scope = *scopes_.back();
          const auto counter = scope.counters.find(expr.text);
          if (counter != scope.counters.end()) return counter->second;
          if (scope.names.contains(expr.text)) return std::nullopt;
        }
        const auto global = globals_.find(expr.text);
        if (global == globals_.end() || global->second.kind != Global::Kind::constant) {
          return std::nullopt;
        }
        return global->second.value;
      }
      case Expr::Kind::unary: {
        const auto value = constant(*expr.args[0]);
        if (!value) return std::nullopt;
        return expr.text == "-" ? -*value : static_cast<double>(*value == 0.0);
      }
      case Expr::Kind::binary: {
        const auto a = constant(*expr.args[0]);
        if (!a) return std::nullopt;
        const auto b = constant(*expr.args[1]);
        if (!b) return std::nullopt;
        return arithmetic(expr.text, *a, *b);
      }
      case Expr::Kind::call: {
        const PureFunction* function = findPure(expr.text);
        if (!function || !expr.named.empty() || expr.args.empty()) return std::nullopt;
        std::vector<double> values;
        for (const ExprPtr& argument : expr.args) {
          const auto value = constant(*argument);
          if (!value) return std::nullopt;
          values.push_back(*value);
        }
        checkCount(expr, *function);
        if (function->arguments == 2) {
          double result = values[0];
          for (std::size_t i = 1; i < values.size(); i++) {
            result = function->apply(result, values[i], 0.0);
          }
          return result;
        }
        values.resize(3);
        return function->apply(values[0], values[1], values[2]);
      }
      default: return std::nullopt;
    }
  }

  [[noreturn]] void explainNotConstant(const Expr& expr) {
    if (expr.kind == Expr::Kind::name) {
      const bool local = !scopes_.empty() && scopes_.back()->names.contains(expr.text);
      if (!local && !globals_.contains(expr.text)) unknown(expr.line, expr.text, false);
      throw Error(expr.line,
                  std::format("\"{}\" can change while playing, so it can't be used here",
                              expr.text));
    }
    if (expr.kind == Expr::Kind::string) throw Error(expr.line, "text can't be used here");
    if (expr.kind == Expr::Kind::call) {
      if (!isBuiltIn(expr.text) && !functions_.contains(expr.text)) {
        unknown(expr.line, expr.text, true);
      }
      if (expr.text == "knob" || expr.text == "delay_line") {
        throw Error(expr.line, std::format("{0}() has to stand alone, as in \"name = {0}(...)\"",
                                           expr.text));
      }
      if (!findPure(expr.text)) {
        throw Error(expr.line, std::format("{}() can't be used here, only inside a function",
                                           expr.text));
      }
    }
    for (const ExprPtr& argument : expr.args) {
      if (!constant(*argument)) explainNotConstant(*argument);
    }
    throw Error(expr.line, "this has to be a fixed number");
  }

  // -------------------------------------------------------------------------
  // Functions
  // -------------------------------------------------------------------------

  // Compiles a function only for its errors.
  void check(const Function& function) {
    const Register top = scratchTop_;
    const std::size_t unitCount = program_.unitCount;
    std::vector<Register> arguments;
    for (std::size_t i = 0; i < function.parameters.size(); i++) arguments.push_back(scratch());
    inlined(function, arguments, false, function.line);
    program_.code.clear();
    program_.unitCount = unitCount;
    scratchTop_ = top;
  }

  Register inlined(const Function& function, const std::vector<Register>& arguments,
                   bool needsValue, int line) {
    for (const Scope* scope : scopes_) {
      if (scope->function == &function) {
        throw Error(line, std::format("{}() can't call itself, not even through another function",
                                      function.name));
      }
    }
    if (scopes_.size() >= 20) throw Error(line, "too many functions calling each other");

    Scope scope{.function = &function, .result = scratch()};
    // Copies, because a function may change its parameters.
    for (std::size_t i = 0; i < arguments.size(); i++) {
      const std::string& name = function.parameters[i];
      const Register copy = scratch();
      scope.registers[name] = copy;
      scope.names.insert(name);
      scope.assigned.insert(name);
      emit(line, {.op = Op::move, .target = copy, .a = arguments[i]});
    }
    std::set<std::string> assigned;
    collectAssigned(function.body, assigned);
    for (const std::string& name : assigned) {
      if (!globals_.contains(name)) scope.names.insert(name);
    }

    scopes_.push_back(&scope);
    block(function.body);
    scopes_.pop_back();

    if (!scope.finished && needsValue) {
      throw Error(function.line,
                  std::format("{}() can reach its end without a \"return\"", function.name));
    }
    for (const std::size_t exit : scope.exits) patch(exit);
    scratchTop_ = static_cast<Register>((scope.result & ~scratchBit) + 1);
    return scope.result;
  }

  void block(const std::vector<Stmt>& statements) {
    for (const Stmt& statement : statements) {
      if (scopes_.back()->finished) {
        throw Error(statement.line,
                    "this line is never reached, because of the \"return\" before it");
      }
      compile(statement);
    }
  }

  void compile(const Stmt& statement) {
    step(statement.line);
    Scope& scope = *scopes_.back();
    switch (statement.kind) {
      case Stmt::Kind::pass: break;
      case Stmt::Kind::assign: assign(statement); break;
      case Stmt::Kind::branch: branch(statement); break;
      case Stmt::Kind::loop: loop(statement); break;
      case Stmt::Kind::give: {
        const Register top = scratchTop_;
        const Register value = compile(*statement.value);
        scratchTop_ = top;
        emit(statement.line, {.op = Op::move, .target = scope.result, .a = value});
        scope.exits.push_back(emit(statement.line, {.op = Op::jump}));
        scope.finished = true;
        break;
      }
      case Stmt::Kind::expression: {
        const Expr& value = *statement.value;
        if (value.kind != Expr::Kind::call && value.kind != Expr::Kind::method) {
          throw Error(statement.line, "this line calculates something but doesn't use it");
        }
        const Register top = scratchTop_;
        call(value, false);
        scratchTop_ = top;
        break;
      }
    }
  }

  void assign(const Stmt& statement) {
    Scope& scope = *scopes_.back();
    const std::string& name = statement.name;
    Register target;
    if (!scope.names.contains(name)) {
      target = globals_.at(name).index;
    } else if (const auto known = scope.registers.find(name); known != scope.registers.end()) {
      target = known->second;
    } else {
      // Allocated before the value's scratch registers, and kept until the
      // function ends.
      target = scope.registers[name] = scratch();
    }

    const Register top = scratchTop_;
    const Register value = compile(*statement.value);
    scratchTop_ = top;
    emit(statement.line, {.op = Op::move, .target = target, .a = value});
    scope.assigned.insert(name);
  }

  void branch(const Stmt& statement) {
    Scope& scope = *scopes_.back();
    const Register top = scratchTop_;
    const Register condition = compile(*statement.value);
    scratchTop_ = top;
    const std::size_t toElse = emit(statement.line, {.op = Op::jumpIfFalse, .a = condition});

    const auto before = scope.assigned;
    block(statement.body);
    const auto afterThen = std::exchange(scope.assigned, before);
    const bool thenFinished = std::exchange(scope.finished, false);

    if (statement.orElse.empty()) {
      patch(toElse);
    } else {
      const std::size_t toEnd = emit(statement.line, {.op = Op::jump});
      patch(toElse);
      block(statement.orElse);
      patch(toEnd);
    }

    // Only what got a value both ways has one for certain, not counting ways that
    // have returned.
    if (scope.finished) {
      scope.assigned = afterThen;
    } else if (!thenFinished) {
      std::erase_if(scope.assigned,
                    [&](const std::string& name) { return !afterThen.contains(name); });
    }
    scope.finished = scope.finished && thenFinished;
  }

  void loop(const Stmt& statement) {
    Scope& scope = *scopes_.back();
    const std::string& name = statement.name;
    if (const Stmt* change = findAssignment(statement.body, name)) {
      throw Error(change->line,
                  std::format("\"{}\" counts the loop, so it can't be changed", name));
    }
    if (scope.names.contains(name) || scope.counters.contains(name) || globals_.contains(name)) {
      throw Error(statement.line,
                  std::format("\"{}\" is already in use, pick another name for the counter", name));
    }
    std::vector<double> limits;
    for (const ExprPtr& limit : statement.range) {
      limits.push_back(fixedNumber(*limit));
      if (limits.back() != std::floor(limits.back()) || std::abs(limits.back()) > 1e6) {
        throw Error(statement.line, "range() needs whole numbers");
      }
    }
    const double from = limits.size() > 1 ? limits[0] : 0.0;
    const double to = limits.size() > 1 ? limits[1] : limits[0];
    const double stride = limits.size() > 2 ? limits[2] : 1.0;
    if (stride == 0.0) throw Error(statement.line, "range() can't move in steps of 0");

    for (double i = from; (stride > 0.0 ? i < to : i > to) && !scope.finished; i += stride) {
      step(statement.line);
      scope.counters[name] = i;
      block(statement.body);
    }
    scope.counters.erase(name);
  }

  // -------------------------------------------------------------------------
  // Expressions. Each returns the register its value is in.
  // -------------------------------------------------------------------------
  Register compile(const Expr& expr) {
    if (const auto value = constant(expr)) return fixedConstant(*value);

    switch (expr.kind) {
      case Expr::Kind::string: throw Error(expr.line, "text can't be used here");
      case Expr::Kind::name: return variable(expr);
      case Expr::Kind::unary: {
        const Register value = compile(*expr.args[0]);
        const Register target = scratch();
        emit(expr.line, {.op = expr.text == "-" ? Op::negate : Op::logicalNot,
                         .target = target,
                         .a = value});
        return target;
      }
      case Expr::Kind::binary: return binary(expr);
      case Expr::Kind::logical: {
        // As in Python, the result is whichever side decided it.
        const Register target = scratch();
        compileInto(target, *expr.args[0]);
        const std::size_t skip = emit(
            expr.line, {.op = expr.text == "and" ? Op::jumpIfFalse : Op::jumpIfTrue, .a = target});
        compileInto(target, *expr.args[1]);
        patch(skip);
        return target;
      }
      case Expr::Kind::conditional: {
        const Register target = scratch();
        const Register condition = compile(*expr.args[1]);
        const std::size_t toElse = emit(expr.line, {.op = Op::jumpIfFalse, .a = condition});
        compileInto(target, *expr.args[0]);
        const std::size_t toEnd = emit(expr.line, {.op = Op::jump});
        patch(toElse);
        compileInto(target, *expr.args[2]);
        patch(toEnd);
        return target;
      }
      default: return call(expr, true);
    }
  }

  void compileInto(Register target, const Expr& expr) {
    const Register value = compile(expr);
    emit(expr.line, {.op = Op::move, .target = target, .a = value});
  }

  Register variable(const Expr& expr) {
    const Scope& scope = *scopes_.back();
    const std::string& name = expr.text;
    if (scope.names.contains(name)) {
      if (!scope.assigned.contains(name)) {
        throw Error(expr.line,
                    std::format("\"{0}\" may not have a value yet here. To keep it from sample to "
                                "sample, add \"{0} = 0\" at the top of the file",
                                name));
      }
      return scope.registers.at(name);
    }
    const auto global = globals_.find(name);
    if (global == globals_.end()) {
      if (functions_.contains(name) || isBuiltIn(name)) {
        throw Error(expr.line,
                    std::format("{0} is a function, so it needs parentheses: {0}(...)", name));
      }
      unknown(expr.line, name, false);
    }
    if (global->second.kind == Global::Kind::delayLine) {
      throw Error(expr.line,
                  std::format("\"{0}\" is a delay line: use {0}.read(ms) or {0}.write(x)", name));
    }
    return global->second.index;
  }

  Register binary(const Expr& expr) {
    static const std::map<std::string, Op, std::less<>> operations = {
        {"+", Op::add},        {"-", Op::subtract},  {"*", Op::multiply},  {"/", Op::divide},
        {"//", Op::floorDivide}, {"%", Op::modulo},  {"**", Op::power},    {"<", Op::less},
        {"<=", Op::lessEqual}, {">", Op::less},      {">=", Op::lessEqual}, {"==", Op::equal},
        {"!=", Op::notEqual}};
    const auto values = compileAll({expr.args[0].get(), expr.args[1].get()});
    Register a = values[0];
    Register b = values[1];
    if (expr.text == ">" || expr.text == ">=") std::swap(a, b);
    const Register target = scratch();
    emit(expr.line, {.op = operations.find(expr.text)->second, .target = target, .a = a, .b = b});
    return target;
  }

  // Values are taken from left to right. If a later one calls a function that
  // changes a variable, the earlier ones must not notice.
  std::vector<Register> compileAll(const std::vector<const Expr*>& expressions) {
    std::vector<Register> registers;
    for (std::size_t i = 0; i < expressions.size(); i++) {
      Register value = compile(*expressions[i]);
      const auto isCalling = [this](const Expr* later) { return callsFunction(*later); };
      if (stateRegisters_.contains(value) &&
          std::any_of(expressions.begin() + static_cast<std::ptrdiff_t>(i) + 1, expressions.end(),
                      isCalling)) {
        const Register copy = scratch();
        emit(expressions[i]->line, {.op = Op::move, .target = copy, .a = value});
        value = copy;
      }
      registers.push_back(value);
    }
    return registers;
  }

  bool callsFunction(const Expr& expr) const {
    if (expr.kind == Expr::Kind::call && functions_.contains(expr.text)) return true;
    return std::ranges::any_of(expr.args, [&](const ExprPtr& e) { return callsFunction(*e); }) ||
           std::ranges::any_of(expr.named, [&](const auto& e) { return callsFunction(*e.second); });
  }

  Register call(const Expr& expr, bool needsValue) {
    if (expr.kind == Expr::Kind::method) return method(expr, needsValue);

    if (const auto function = functions_.find(expr.text); function != functions_.end()) {
      std::vector<Parameter> parameters;
      for (const std::string& name : function->second->parameters) parameters.push_back({name});
      return inlined(*function->second, compileAll(bind(expr, parameters)), needsValue, expr.line);
    }
    if (const PureFunction* function = findPure(expr.text)) return pureCall(expr, *function);
    if (const auto unit = units().find(expr.text); unit != units().end()) {
      return unitCall(expr, unit->second);
    }

    if (expr.text == "knob" || expr.text == "delay_line") {
      throw Error(expr.line, std::format("{}() belongs at the top of the file, outside functions",
                                         expr.text));
    }
    if (expr.text == "range") throw Error(expr.line, "range() only works in a \"for\" line");
    if (globals_.contains(expr.text) || scopes_.back()->names.contains(expr.text)) {
      throw Error(expr.line, std::format("\"{}\" is a value, not a function", expr.text));
    }
    unknown(expr.line, expr.text, true);
  }

  Register pureCall(const Expr& expr, const PureFunction& function) {
    if (!expr.named.empty()) {
      throw Error(expr.line, std::format("{}() takes its values without names", expr.text));
    }
    checkCount(expr, function);
    std::vector<const Expr*> arguments;
    for (const ExprPtr& argument : expr.args) arguments.push_back(argument.get());
    auto values = compileAll(arguments);
    const auto index = static_cast<std::uint16_t>(&function - pureFunctions().data());
    const Register target = scratch();
    if (function.arguments == 2) {
      Register left = values[0];
      for (std::size_t i = 1; i < values.size(); i++) {
        emit(expr.line,
             {.op = Op::call, .target = target, .a = left, .b = values[i], .extra = index});
        left = target;
      }
    } else {
      values.resize(3);
      emit(expr.line, {.op = Op::call,
                       .target = target,
                       .a = values[0],
                       .b = values[1],
                       .c = values[2],
                       .extra = index});
    }
    return target;
  }

  Register unitCall(const Expr& expr, const Unit& unit) {
    const auto arguments = bind(expr, unit.parameters);
    std::vector<const Expr*> given;
    for (const Expr* argument : arguments) {
      if (argument) given.push_back(argument);
    }
    auto values = compileAll(given);
    // Only trailing ones can be missing, and those have a default.
    for (std::size_t i = values.size(); i < arguments.size(); i++) {
      values.push_back(fixedConstant(*unit.parameters[i].fallback));
    }
    values.resize(3);
    const Register target = scratch();
    // Each place a unit is used gets its own memory.
    emit(expr.line, {.op = unit.op,
                     .target = target,
                     .a = values[0],
                     .b = values[1],
                     .c = values[2],
                     .extra = static_cast<std::uint16_t>(program_.unitCount++)});
    return target;
  }

  Register method(const Expr& expr, bool needsValue) {
    const auto object = globals_.find(expr.object);
    const bool local = scopes_.back()->names.contains(expr.object);
    if (!local && object == globals_.end()) unknown(expr.line, expr.object, false);
    if (local || object->second.kind != Global::Kind::delayLine) {
      throw Error(expr.line, std::format("only delay lines have .{}()", expr.text));
    }
    const std::uint16_t line = object->second.index;
    if (expr.text == "read") {
      const Register ms = compileAll(bind(expr, {{"ms"}}))[0];
      const Register target = scratch();
      emit(expr.line, {.op = Op::read, .target = target, .a = ms, .extra = line});
      return target;
    }
    if (expr.text == "write") {
      if (needsValue) throw Error(expr.line, ".write() doesn't give a value back");
      const Register value = compileAll(bind(expr, {{"x"}}))[0];
      emit(expr.line, {.op = Op::write, .a = value, .extra = line});
      return value;
    }
    throw Error(expr.line, std::format("a delay line has .read(ms) and .write(x), but no .{}()",
                                       expr.text));
  }

  // Sorts a call's values into the order of the parameters. Null where the
  // default applies.
  static std::vector<const Expr*> bind(const Expr& call, const std::vector<Parameter>& parameters) {
    std::vector<const Expr*> bound(parameters.size(), nullptr);
    if (call.args.size() > parameters.size()) {
      throw Error(call.line,
                  std::format("{}() takes {} value{}, not {}", call.text, parameters.size(),
                              parameters.size() == 1 ? "" : "s", call.args.size()));
    }
    for (std::size_t i = 0; i < call.args.size(); i++) bound[i] = call.args[i].get();
    for (const auto& [name, value] : call.named) {
      const auto parameter = std::ranges::find(parameters, name, &Parameter::name);
      if (parameter == parameters.end()) {
        throw Error(call.line, std::format("{}() has nothing called \"{}\"", call.text, name));
      }
      const Expr*& slot = bound[static_cast<std::size_t>(parameter - parameters.begin())];
      if (slot) throw Error(call.line, std::format("{}() is given \"{}\" twice", call.text, name));
      slot = value.get();
    }
    for (std::size_t i = 0; i < parameters.size(); i++) {
      if (!bound[i] && !parameters[i].fallback) {
        throw Error(call.line,
                    std::format("{}() also needs \"{}\"", call.text, parameters[i].name));
      }
    }
    return bound;
  }

  static void checkCount(const Expr& call, const PureFunction& function) {
    const auto wanted = static_cast<std::size_t>(function.arguments);
    const bool orMore = function.arguments == 2;
    if (orMore ? call.args.size() < wanted : call.args.size() != wanted) {
      throw Error(call.line, std::format("{}() takes {}{} value{}", call.text,
                                         orMore ? "at least " : "", wanted, wanted == 1 ? "" : "s"));
    }
  }

  // -------------------------------------------------------------------------
  // Registers and code
  // -------------------------------------------------------------------------
  Register fixed(double value) {
    if (program_.registers.size() >= scratchBit - 1) tooLarge(1);
    program_.registers.push_back(value);
    return static_cast<Register>(program_.registers.size() - 1);
  }
  Register fixedConstant(double value) {
    // Keyed by its bits: -0.0 equals 0.0, and NaN doesn't equal itself.
    const auto [entry, isNew] = constants_.try_emplace(std::bit_cast<std::uint64_t>(value));
    if (isNew) entry->second = fixed(value);
    return entry->second;
  }
  Register scratch() {
    if (scratchTop_ >= scratchBit - 1) tooLarge(1);
    const Register index = scratchTop_++;
    scratchCount_ = std::max(scratchCount_, scratchTop_);
    return static_cast<Register>(index | scratchBit);
  }

  std::size_t emit(int line, Instruction instruction) {
    if (program_.code.size() >= maxInstructions) tooLarge(line);
    program_.code.push_back(instruction);
    return program_.code.size() - 1;
  }
  void patch(std::size_t jump) {
    program_.code[jump].extra = static_cast<std::uint16_t>(program_.code.size());
  }
  void step(int line) {
    if (++steps_ > maxSteps) tooLarge(line);
  }
  [[noreturn]] static void tooLarge(int line) {
    throw Error(line, "this pedal is too large. Loops count once per round");
  }

  void finish(int line) {
    const std::size_t fixedCount = program_.registers.size();
    const auto place = [&](Register& index) {
      if (index & scratchBit) index = static_cast<Register>(fixedCount + (index & ~scratchBit));
    };
    for (Instruction& instruction : program_.code) {
      place(instruction.target);
      place(instruction.a);
      place(instruction.b);
      place(instruction.c);
      program_.cost += costOf(instruction.op);
    }
    place(program_.input);
    place(program_.output);
    program_.registers.resize(fixedCount + scratchCount_);

    if (program_.cost > maxCost) {
      throw Error(line, std::format("this pedal does too much work for every sample: {}, and the "
                                    "limit is {}. Loops count once per round",
                                    program_.cost, maxCost));
    }
  }

  const Module& module_;
  Program program_;
  std::map<std::string, const Function*, std::less<>> functions_;
  std::map<std::string, Global, std::less<>> globals_;
  std::set<std::string> changed_;  // given a value by some function
  std::set<Register> stateRegisters_;
  std::map<std::uint64_t, Register> constants_;
  std::vector<Scope*> scopes_;
  Register scratchTop_ = 0;
  Register scratchCount_ = 0;
  double totalDelayMs_ = 0.0;
  int steps_ = 0;
};

}  // namespace

Program compile(std::string_view source, double sampleRate) {
  const Module module = parse(source);
  return Compiler(module, sampleRate).run();
}

}  // namespace amp::script
