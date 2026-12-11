#include "ExpressionParser.h"

#include <cmath>

namespace analog::topbar {

namespace {

// Recursive descent: expression -> term -> factor. Any failure sets ok to false.
class Parser {
public:
  explicit Parser(juce::String source) : text(std::move(source)) {}

  std::optional<double> parseAll() {
    const double value = expression();
    skipSpaces();
    if (!ok || position != text.length() || !std::isfinite(value))
      return std::nullopt;
    return value;
  }

private:
  double expression() {
    double value = term();
    while (ok && (peek() == '+' || peek() == '-')) {
      const bool plus = text[position++] == '+';
      const double right = term();
      value = plus ? value + right : value - right;
    }
    return value;
  }

  double term() {
    double value = factor();
    while (ok && (peek() == '*' || peek() == '/')) {
      const bool times = text[position++] == '*';
      const double right = factor();
      if (!times && right == 0.0)
        ok = false;
      else
        value = times ? value * right : value / right;
    }
    return value;
  }

  double factor() {
    const juce::juce_wchar c = peek();
    if (c == '-' || c == '+') {
      ++position;
      const double value = factor();
      return c == '-' ? -value : value;
    }
    if (c == '(') {
      ++position;
      const double value = expression();
      if (peek() != ')')
        ok = false;
      else
        ++position;
      return value;
    }
    return number();
  }

  // Spaces are legal only between tokens, never inside a number.
  void skipSpaces() {
    while (position < text.length() && (text[position] == ' ' || text[position] == '	'))
      ++position;
  }

  double number() {
    skipSpaces();
    const int start = position;
    while (position < text.length() &&
           (juce::CharacterFunctions::isDigit(text[position]) || text[position] == '.'))
      ++position;
    const auto digits = text.substring(start, position);
    if (digits.isEmpty() || digits.containsOnly(".") || digits.indexOfChar('.') != digits.lastIndexOfChar('.'))
      ok = false;
    return digits.getDoubleValue();
  }

  juce::juce_wchar peek() {
    skipSpaces();
    return position < text.length() ? text[position] : 0;
  }

  juce::String text;
  int position = 0;
  bool ok = true;
};

} // namespace

std::optional<double> evaluateExpression(const juce::String &input,
                                         double currentValue) {
  const auto body = input.removeCharacters(" \t");
  if (body.length() >= 2 && body[0] == body[1] &&
      juce::String("+-*/").containsChar(body[0])) {
    const auto operand = Parser(body.substring(2)).parseAll();
    if (!operand)
      return std::nullopt;
    switch (body[0]) {
    case '+': return currentValue + *operand;
    case '-': return currentValue - *operand;
    case '*': return currentValue * *operand;
    default:
      if (*operand == 0.0)
        return std::nullopt;
      return currentValue / *operand;
    }
  }
  return Parser(body).parseAll();
}

} // namespace analog::topbar
