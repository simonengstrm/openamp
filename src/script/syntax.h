#pragma once
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace amp::script {

// What a script looks like after parsing, before any of it has a meaning.

struct Expr;
using ExprPtr = std::unique_ptr<Expr>;

struct Expr {
  enum class Kind {
    number,       // number
    string,       // text
    name,         // text
    unary,        // text: "-" or "not"; args: operand
    binary,       // text: + - * / // % ** < <= > >= == !=; args: left, right
    logical,      // text: "and" or "or"; args: left, right
    conditional,  // args: value, condition, otherwise
    call,         // text: function; args, named
    method,       // object.text(args), with the object's name in `object`
  };

  Kind kind;
  int line;
  double number = 0.0;
  std::string text = {};
  std::string object = {};
  std::vector<ExprPtr> args = {};
  std::vector<std::pair<std::string, ExprPtr>> named = {};
  int depth = 1;  // of the tree below; the parser keeps it safe to recurse into
};

struct Stmt {
  enum class Kind {
    assign,      // name = value
    expression,  // value
    branch,      // if value: body, else: orElse
    loop,        // for name in range(range...): body
    give,        // return value
    pass,
  };

  Kind kind;
  int line;
  std::string name = {};
  ExprPtr value = {};
  std::vector<ExprPtr> range = {};
  std::vector<Stmt> body = {};
  std::vector<Stmt> orElse = {};
};

struct Function {
  std::string name;
  std::vector<std::string> parameters;
  std::vector<Stmt> body;
  int line;
};

struct Module {
  std::vector<Stmt> top;  // only assignments
  std::vector<Function> functions;
};

// Anything wrong with a script, worded for the person who wrote it.
class Error : public std::runtime_error {
 public:
  Error(int line, const std::string& message) : std::runtime_error(message), line(line) {}
  int line;
};

Module parse(std::string_view source);  // throws Error

}  // namespace amp::script
