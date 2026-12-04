#include <algorithm>
#include <format>
#include <initializer_list>
#include <map>

#include "syntax.h"
#include "text/parse_number.h"

namespace amp::script {

namespace {

constexpr int maxNesting = 60;  // of parentheses and blocks
// Of one expression's tree. Long sums such as a + b + c + ... are deep as well.
constexpr int maxDepth = 300;

struct Token {
  enum class Kind { number, string, name, symbol, newline, indent, dedent, end };
  Kind kind;
  std::string text;
  double number;
  int line;
};

bool isDigit(char c) { return c >= '0' && c <= '9'; }
bool isNameStart(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; }

// ---------------------------------------------------------------------------
// Text to tokens. Indentation becomes indent and dedent tokens, as in Python.
// ---------------------------------------------------------------------------
std::vector<Token> tokenize(std::string_view source) {
  if (source.starts_with("\xEF\xBB\xBF")) source.remove_prefix(3);

  std::vector<Token> tokens;
  std::vector<std::size_t> indents{0};
  std::size_t at = 0;
  int line = 1;
  int parentheses = 0;
  bool lineStart = true;
  const auto add = [&](Token::Kind kind, std::string text = {}, double number = 0.0) {
    tokens.push_back({kind, std::move(text), number, line});
  };
  const auto peek = [&](std::size_t ahead = 0) {
    return at + ahead < source.size() ? source[at + ahead] : '\0';
  };

  while (at < source.size()) {
    if (lineStart) {
      std::size_t width = 0;
      bool tab = false, space = false;
      for (; peek() == ' ' || peek() == '\t'; at++) {
        (peek() == '\t' ? tab : space) = true;
        width += peek() == '\t' ? 4 : 1;
      }
      // Blank lines and comments say nothing about blocks.
      if (peek() != '\n' && peek() != '\r' && peek() != '#' && at < source.size()) {
        if (tab && space) throw Error(line, "this line is indented with both tabs and spaces");
        if (width > indents.back()) {
          indents.push_back(width);
          add(Token::Kind::indent);
        }
        while (width < indents.back()) {
          indents.pop_back();
          add(Token::Kind::dedent);
        }
        if (width != indents.back()) {
          throw Error(line, "this line's indentation doesn't match any block above it");
        }
      }
      lineStart = false;
      continue;
    }

    const char c = peek();
    if (c == '\n') {
      if (parentheses == 0) {
        if (!tokens.empty() && tokens.back().kind != Token::Kind::newline &&
            tokens.back().kind != Token::Kind::dedent) {
          add(Token::Kind::newline);
        }
        lineStart = true;
      }
      at++;
      line++;
    } else if (c == ' ' || c == '\t' || c == '\r') {
      at++;
    } else if (c == '#') {
      while (at < source.size() && peek() != '\n') at++;
    } else if (isDigit(c) || (c == '.' && isDigit(peek(1)))) {
      const std::size_t begin = at;
      while (isDigit(peek())) at++;
      if (peek() == '.') at++;
      while (isDigit(peek())) at++;
      const std::size_t sign = peek(1) == '+' || peek(1) == '-' ? 1 : 0;
      if ((peek() == 'e' || peek() == 'E') && isDigit(peek(1 + sign))) {
        at += 1 + sign;
        while (isDigit(peek())) at++;
      }
      const auto value = parseNumber(source.substr(begin, at - begin));
      if (!value || isNameStart(peek()) || isDigit(peek())) {
        throw Error(line, "this number isn't written correctly");
      }
      add(Token::Kind::number, {}, *value);
    } else if (isNameStart(c)) {
      const std::size_t begin = at;
      while (isNameStart(peek()) || isDigit(peek())) at++;
      add(Token::Kind::name, std::string(source.substr(begin, at - begin)));
    } else if (c == '"' || c == '\'') {
      const std::size_t begin = ++at;
      while (at < source.size() && peek() != c && peek() != '\n') at++;
      if (peek() != c) throw Error(line, "this text has no closing quote");
      add(Token::Kind::string, std::string(source.substr(begin, at - begin)));
      at++;
    } else {
      static constexpr std::string_view symbols[] = {
          "**", "//", "<=", ">=", "==", "!=", "+=", "-=", "*=", "/=", "+", "-", "*", "/",
          "%",  "<",  ">",  "=",  "(",  ")",  ",",  ":",  ".",  "[",  "]", "{", "}"};
      const auto symbol = std::ranges::find_if(
          symbols, [&](std::string_view s) { return source.substr(at).starts_with(s); });
      if (symbol == std::end(symbols)) {
        throw Error(line, c > ' ' && c < 127 ? std::format("\"{}\" means nothing here", c)
                                             : "this line contains a character I can't read");
      }
      if (*symbol == "(") parentheses++;
      if (*symbol == ")" && parentheses > 0) parentheses--;
      add(Token::Kind::symbol, std::string(*symbol));
      at += symbol->size();
    }
  }

  if (!tokens.empty() && tokens.back().kind != Token::Kind::newline) add(Token::Kind::newline);
  for (; indents.size() > 1; indents.pop_back()) add(Token::Kind::dedent);
  add(Token::Kind::end);
  return tokens;
}

// Python that people will reasonably try, and what to do instead.
const std::map<std::string, std::string, std::less<>> unavailable = {
    {"while", "there is no \"while\": loops need a known length, as in \"for i in range(4):\""},
    {"import", "there is nothing to import: all functions are already available"},
    {"from", "there is nothing to import: all functions are already available"},
    {"class", "there are no classes"},
    {"lambda", "there is no \"lambda\": write a function with \"def\""},
    {"global", "\"global\" isn't needed: names from the top of the file can be changed anywhere"},
    {"nonlocal", "\"nonlocal\" isn't needed, and functions can't be nested"},
    {"break", "there is no \"break\": put the rest of the loop in an \"if\""},
    {"continue", "there is no \"continue\": put the rest of the loop in an \"if\""},
    {"try", "there is no \"try\": nothing can fail while a pedal runs"},
    {"print", "there is no \"print\": it would stall the sound"},
    {"None", "there is no \"None\": every value is a number"},
};

const std::initializer_list<std::string_view> reserved = {
    "def", "return", "if", "elif", "else", "for", "in", "and", "or", "not", "pass", "True", "False"};

class Parser {
 public:
  explicit Parser(std::string_view source) : tokens_(tokenize(source)) {}

  Module module() {
    Module module;
    while (current().kind != Token::Kind::end) {
      if (current().kind == Token::Kind::indent) fail("this line shouldn't be indented");
      if (isWord("def")) {
        module.functions.push_back(function());
        continue;
      }
      Stmt statement = simpleOrBlock();
      if (statement.kind == Stmt::Kind::give) {
        throw Error(statement.line, "\"return\" only works inside a function");
      }
      if (statement.kind != Stmt::Kind::assign) {
        throw Error(statement.line,
                    "outside functions there can only be lines like \"name = value\"");
      }
      module.top.push_back(std::move(statement));
    }
    return module;
  }

 private:
  // --- tokens ---
  const Token& current() const { return tokens_[at_]; }
  const Token& next() { return tokens_[at_ + 1 < tokens_.size() ? at_++ : at_]; }
  bool isSymbol(std::string_view text) const {
    return current().kind == Token::Kind::symbol && current().text == text;
  }
  bool isWord(std::string_view text) const {
    return current().kind == Token::Kind::name && current().text == text;
  }
  bool acceptSymbol(std::string_view text) { return isSymbol(text) && (next(), true); }
  bool acceptWord(std::string_view text) { return isWord(text) && (next(), true); }

  [[noreturn]] void fail(const std::string& message) const { throw Error(current().line, message); }

  std::string found() const {
    switch (current().kind) {
      case Token::Kind::newline:
      case Token::Kind::end: return "the line ends";
      case Token::Kind::indent:
      case Token::Kind::dedent: return "the indentation changes";
      case Token::Kind::number: return "there is a number";
      case Token::Kind::string: return "there is text in quotes";
      default: return std::format("there is \"{}\"", current().text);
    }
  }
  void expectSymbol(std::string_view text, std::string_view where) {
    if (!acceptSymbol(text)) fail(std::format("expected \"{}\" {}, but {}", text, where, found()));
  }
  void expectNewline() {
    if (isSymbol("=")) fail("only a plain name can be given a value with \"=\"");
    if (current().kind != Token::Kind::newline) {
      fail(std::format("expected the line to end, but {}", found()));
    }
    next();
  }
  std::string newName(std::string_view what) {
    if (current().kind != Token::Kind::name) fail(std::format("expected {}, but {}", what, found()));
    checkAvailable();
    if (std::ranges::find(reserved, current().text) != reserved.end()) {
      fail(std::format("\"{}\" has a special meaning and can't be used as a name", current().text));
    }
    return next().text;
  }
  void checkAvailable() const {
    if (current().kind != Token::Kind::name) return;
    if (const auto hint = unavailable.find(current().text); hint != unavailable.end()) {
      fail(hint->second);
    }
  }

  struct Nesting {
    explicit Nesting(Parser& parser) : parser(parser) {
      if (++parser.nesting_ > maxNesting) parser.fail("this is nested too deeply");
    }
    ~Nesting() { parser.nesting_--; }
    Parser& parser;
  };

  // --- statements ---
  Function function() {
    const int line = next().line;
    Function function{newName("a function name"), {}, {}, line};
    expectSymbol("(", "after the function name");
    while (!isSymbol(")")) {
      function.parameters.push_back(newName("a parameter name"));
      if (!acceptSymbol(",")) break;
    }
    expectSymbol(")", "after the parameters");
    function.body = block();
    return function;
  }

  std::vector<Stmt> block() {
    const Nesting nesting(*this);
    expectSymbol(":", "at the end of the line");
    std::vector<Stmt> statements;
    if (current().kind != Token::Kind::newline) {  // if x > 1: return 1
      statements.push_back(simple());
      return statements;
    }
    next();
    if (current().kind != Token::Kind::indent) fail("the lines after a \":\" must be indented");
    next();
    while (current().kind != Token::Kind::dedent) {
      if (current().kind == Token::Kind::indent) fail("this line is indented too far");
      if (isWord("def")) fail("functions can't be defined inside other functions");
      statements.push_back(simpleOrBlock());
    }
    next();
    return statements;
  }

  Stmt simpleOrBlock() {
    if (isWord("if")) return branch();
    if (isWord("for")) return loop();
    if (isWord("else") || isWord("elif")) fail("this has no \"if\" before it");
    return simple();
  }

  Stmt branch() {
    const Nesting nesting(*this);
    Stmt statement{.kind = Stmt::Kind::branch, .line = next().line};
    statement.value = expression();
    if (isSymbol("=")) fail("to compare two values, use \"==\"");
    statement.body = block();
    if (isWord("elif")) {
      statement.orElse.push_back(branch());
    } else if (acceptWord("else")) {
      statement.orElse = block();
    }
    return statement;
  }

  Stmt loop() {
    Stmt statement{.kind = Stmt::Kind::loop, .line = next().line};
    statement.name = newName("a name for the loop's counter");
    if (!acceptWord("in") || !acceptWord("range") || !acceptSymbol("(")) {
      fail("loops are written \"for i in range(4):\"");
    }
    while (!isSymbol(")")) {
      statement.range.push_back(expression());
      if (!acceptSymbol(",")) break;
    }
    expectSymbol(")", "after the range");
    if (statement.range.empty() || statement.range.size() > 3) {
      throw Error(statement.line, "range() takes one to three numbers");
    }
    statement.body = block();
    return statement;
  }

  Stmt simple() {
    checkAvailable();
    const int line = current().line;
    if (isWord("if") || isWord("for")) fail("put this on a line of its own");
    if (acceptWord("pass")) {
      expectNewline();
      return {.kind = Stmt::Kind::pass, .line = line};
    }
    if (acceptWord("return")) {
      if (current().kind == Token::Kind::newline) fail("\"return\" needs a value");
      Stmt statement{.kind = Stmt::Kind::give, .line = line, .value = expression()};
      expectNewline();
      return statement;
    }

    const Token& following = tokens_[std::min(at_ + 1, tokens_.size() - 1)];
    if (current().kind == Token::Kind::name && following.kind == Token::Kind::symbol) {
      const std::string& symbol = following.text;
      if (symbol == "=") {
        Stmt statement{.kind = Stmt::Kind::assign, .line = line, .name = newName("a name")};
        next();
        statement.value = expression();
        expectNewline();
        return statement;
      }
      if (symbol == "+=" || symbol == "-=" || symbol == "*=" || symbol == "/=") {
        // a += b is a = a + b
        Stmt statement{.kind = Stmt::Kind::assign, .line = line, .name = newName("a name")};
        next();
        auto sum = make(Expr::Kind::binary, line, symbol.substr(0, 1));
        auto self = make(Expr::Kind::name, line, statement.name);
        attach(*sum, std::move(self));
        attach(*sum, expression());
        statement.value = std::move(sum);
        expectNewline();
        return statement;
      }
    }

    Stmt statement{.kind = Stmt::Kind::expression, .line = line, .value = expression()};
    expectNewline();
    return statement;
  }

  // --- expressions, loosest binding first ---
  static ExprPtr make(Expr::Kind kind, int line, std::string text = {}) {
    return std::make_unique<Expr>(Expr{.kind = kind, .line = line, .text = std::move(text)});
  }
  static ExprPtr checked(const Expr& parent, ExprPtr child) {
    if (child->depth >= maxDepth) {
      throw Error(parent.line, "this expression is too long, split it up");
    }
    return child;
  }
  static void attach(Expr& parent, ExprPtr child) {
    parent.depth = std::max(parent.depth, child->depth + 1);
    parent.args.push_back(checked(parent, std::move(child)));
  }
  static ExprPtr combine(Expr::Kind kind, int line, std::string text, ExprPtr a, ExprPtr b) {
    auto result = make(kind, line, std::move(text));
    attach(*result, std::move(a));
    attach(*result, std::move(b));
    return result;
  }

  ExprPtr expression() {
    const Nesting nesting(*this);
    auto value = orExpression();
    if (!isWord("if")) return value;
    const int line = next().line;
    auto condition = orExpression();
    if (!acceptWord("else")) fail("\"a if condition\" also needs \"else b\"");
    auto result = combine(Expr::Kind::conditional, line, {}, std::move(value), std::move(condition));
    attach(*result, expression());
    return result;
  }

  ExprPtr orExpression() {
    auto left = andExpression();
    while (isWord("or")) {
      const int line = next().line;
      left = combine(Expr::Kind::logical, line, "or", std::move(left), andExpression());
    }
    return left;
  }
  ExprPtr andExpression() {
    auto left = notExpression();
    while (isWord("and")) {
      const int line = next().line;
      left = combine(Expr::Kind::logical, line, "and", std::move(left), notExpression());
    }
    return left;
  }
  ExprPtr notExpression() {
    if (!isWord("not")) return comparison();
    const Nesting nesting(*this);
    auto result = make(Expr::Kind::unary, next().line, "not");
    attach(*result, notExpression());
    return result;
  }
  bool isComparison() const {
    return isSymbol("<") || isSymbol("<=") || isSymbol(">") || isSymbol(">=") || isSymbol("==") ||
           isSymbol("!=");
  }
  ExprPtr comparison() {
    auto left = sum();
    if (!isComparison()) return left;
    const Token symbol = next();
    auto result = combine(Expr::Kind::binary, symbol.line, symbol.text, std::move(left), sum());
    if (isComparison()) fail("compare two values at a time, joined by \"and\"");
    return result;
  }
  ExprPtr sum() {
    auto left = product();
    while (isSymbol("+") || isSymbol("-")) {
      const Token symbol = next();
      left = combine(Expr::Kind::binary, symbol.line, symbol.text, std::move(left), product());
    }
    return left;
  }
  ExprPtr product() {
    auto left = unary();
    while (isSymbol("*") || isSymbol("/") || isSymbol("//") || isSymbol("%")) {
      const Token symbol = next();
      left = combine(Expr::Kind::binary, symbol.line, symbol.text, std::move(left), unary());
    }
    return left;
  }
  ExprPtr unary() {
    const Nesting nesting(*this);
    if (acceptSymbol("+")) return unary();
    if (isSymbol("-")) {
      auto result = make(Expr::Kind::unary, next().line, "-");
      attach(*result, unary());
      return result;
    }
    auto base = primary();
    if (!isSymbol("**")) return base;
    const int line = next().line;
    return combine(Expr::Kind::binary, line, "**", std::move(base), unary());
  }

  ExprPtr primary() {
    checkAvailable();
    const int line = current().line;
    if (current().kind == Token::Kind::number) {
      auto result = make(Expr::Kind::number, line);
      result->number = next().number;
      return result;
    }
    if (current().kind == Token::Kind::string) return make(Expr::Kind::string, line, next().text);
    if (isWord("True") || isWord("False")) {
      auto result = make(Expr::Kind::number, line);
      result->number = next().text == "True" ? 1.0 : 0.0;
      return result;
    }
    if (acceptSymbol("(")) {
      auto result = expression();
      expectSymbol(")", "to close the parenthesis");
      return result;
    }
    if (isSymbol("[") || isSymbol("{")) fail("there are no lists or dictionaries");
    if (current().kind != Token::Kind::name) fail(std::format("expected a value, but {}", found()));

    const std::string name = newName("a value");
    ExprPtr result;
    if (isSymbol("(")) {
      result = make(Expr::Kind::call, line, name);
      arguments(*result);
    } else if (acceptSymbol(".")) {
      result = make(Expr::Kind::method, line, newName("what to do, as in \"line.read(300)\""));
      result->object = name;
      if (!isSymbol("(")) fail(std::format("expected \"(\" after \"{}\", but {}", result->text, found()));
      arguments(*result);
    } else {
      result = make(Expr::Kind::name, line, name);
    }
    if (isSymbol("[")) fail("there are no lists; to remember sound, use delay_line()");
    return result;
  }

  void arguments(Expr& call) {
    next();
    while (!isSymbol(")")) {
      const Token& following = tokens_[std::min(at_ + 1, tokens_.size() - 1)];
      if (current().kind == Token::Kind::name && following.kind == Token::Kind::symbol &&
          following.text == "=") {
        std::string name = next().text;
        next();
        ExprPtr value = expression();
        call.depth = std::max(call.depth, value->depth + 1);
        call.named.emplace_back(std::move(name), checked(call, std::move(value)));
      } else {
        if (!call.named.empty()) fail("values with a name have to come last");
        attach(call, expression());
      }
      if (!acceptSymbol(",")) break;
    }
    expectSymbol(")", std::format("to close {}(", call.text));
  }

  std::vector<Token> tokens_;
  std::size_t at_ = 0;
  int nesting_ = 0;
};

}  // namespace

Module parse(std::string_view source) { return Parser(source).module(); }

}  // namespace amp::script
