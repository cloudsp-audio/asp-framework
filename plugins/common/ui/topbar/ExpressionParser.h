#pragma once

#include <juce_core/juce_core.h>

#include <optional>

namespace analog::topbar {

// Evaluates typed maths: + - * / ( ), '.' decimals, spaces ignored, unary
// minus. A leading doubled operator (--, ++, **, //) applies to currentValue
// ("--1" is current - 1). Returns nothing for bad syntax, division by zero or
// an empty entry.
std::optional<double> evaluateExpression(const juce::String &text,
                                         double currentValue);

} // namespace analog::topbar
