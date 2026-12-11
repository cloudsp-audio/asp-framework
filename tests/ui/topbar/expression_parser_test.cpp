// Type-in expression parser (plugins/common/ui/topbar/ExpressionParser.{h,cpp}, analog::topbar).
//
// Rules confirmed by the user (2026-11-25), exact values, tolerance 1e-12 for decimal rounding:
// 1. Operators + - * / and ( ), normal precedence, unary minus.
// 2. Only '.' is a decimal separator; spaces are legal between tokens, never inside a number.
// 3. A leading doubled operator (--, ++, **, //) applies to the current value.
// 4. Division by zero, bad syntax and an empty entry give no result.
#include "ExpressionParser.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

using analog::topbar::evaluateExpression;
using Catch::Matchers::WithinAbs;

namespace {

constexpr double tolerance = 1e-12;
constexpr double anyCurrent = 123.0;

void requireValue(const char *text, double current, double expected) {
  INFO("input \"" << text << "\", current " << current);
  const auto result = evaluateExpression(juce::String(text), current);
  REQUIRE(result.has_value());
  CHECK_THAT(*result, WithinAbs(expected, tolerance));
}

void requireNoResult(const char *text, double current) {
  INFO("input \"" << text << "\", current " << current);
  CHECK_FALSE(evaluateExpression(juce::String(text), current).has_value());
}

} // namespace

TEST_CASE("expression parser: arithmetic and precedence", "[expression_parser_arithmetic]") {
  SECTION("1/2 - 0.2") { requireValue("1/2 - 0.2", anyCurrent, 0.3); }
  SECTION("(2+3)*2") { requireValue("(2+3)*2", anyCurrent, 10.0); }
  SECTION("-1") { requireValue("-1", anyCurrent, -1.0); }
  SECTION("1--1") { requireValue("1--1", anyCurrent, 2.0); }
}

TEST_CASE("expression parser: doubled operator applies to current", "[expression_parser_relative]") {
  SECTION("--1") { requireValue("--1", 5.0, 4.0); }
  SECTION("++2.5") { requireValue("++2.5", 5.0, 7.5); }
  SECTION("**2") { requireValue("**2", 5.0, 10.0); }
  SECTION("//2") { requireValue("//2", 5.0, 2.5); }
  SECTION("--(1+0.5)") { requireValue("--(1+0.5)", 5.0, 3.5); }
}

TEST_CASE("expression parser: invalid entries give no result", "[expression_parser_invalid]") {
  SECTION("//0") { requireNoResult("//0", 5.0); }
  SECTION("1/0") { requireNoResult("1/0", anyCurrent); }
  SECTION("1+") { requireNoResult("1+", anyCurrent); }
  SECTION("(1") { requireNoResult("(1", anyCurrent); }
  SECTION("empty") { requireNoResult("", anyCurrent); }
  SECTION("abc") { requireNoResult("abc", anyCurrent); }
}

TEST_CASE("expression parser: spaces inside a number (report only)", "[expression_parser_report]") {
  for (const char *text : {" 1 . 5 ", "1 .5"}) {
    const auto result = evaluateExpression(juce::String(text), anyCurrent);
    std::cout << "REPORT \"" << text << "\" -> "
              << (result ? juce::String(*result, 6).toStdString() : std::string("no result"))
              << '\n';
  }
  SUCCEED();
}
