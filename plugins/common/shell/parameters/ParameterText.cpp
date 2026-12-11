#include "ParameterText.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>

namespace analog::parameters {

namespace {

// Lower case, no spaces, decimal comma read as a point.
juce::String normalised(const juce::String &text) {
    return text.toLowerCase().removeCharacters(" \t\r\n").replaceCharacter(',', '.');
}

bool stripSuffix(juce::String &text, const char *suffix) {
    if (!text.endsWith(suffix))
        return false;
    text = text.dropLastCharacters(juce::String(suffix).length());
    return true;
}

// Accepts [+|-]digits[.digits]; anything else is not a number.
std::optional<double> parseNumber(const juce::String &text) {
    const auto body = text.startsWithChar('+') || text.startsWithChar('-') ? text.substring(1)
                                                                            : text;
    if (!body.containsAnyOf("0123456789") || !body.containsOnly("0123456789.") ||
        body.indexOfChar('.') != body.lastIndexOfChar('.'))
        return std::nullopt;
    return text.getDoubleValue();
}

std::optional<float> parseClamped(juce::String text, std::initializer_list<const char *> units,
                                  float minimum, float maximum) {
    for (const auto *unit : units)
        if (stripSuffix(text, unit))
            break;
    const auto number = parseNumber(text);
    if (!number)
        return std::nullopt;
    return std::clamp(static_cast<float>(*number), minimum, maximum);
}

} // namespace

juce::String dialText(float value) { return juce::String(value, 1); }

std::optional<float> parseDial(const juce::String &text, float minimum, float maximum) {
    return parseClamped(normalised(text), {}, minimum, maximum);
}

juce::String gainDbText(float valueDb) {
    // Rounded first so values that show as 0.0 get no sign; "+ 0.0f" turns -0 into 0.
    const float rounded = std::round(valueDb * 10.0f) / 10.0f + 0.0f;
    const auto number = juce::String(rounded, 1);
    return (rounded > 0.0f ? "+" + number : number) + " dB";
}

std::optional<float> parseGainDb(const juce::String &text, float minimumDb, float maximumDb) {
    return parseClamped(normalised(text), {"db"}, minimumDb, maximumDb);
}

juce::String percentText(float percent) { return juce::String(percent, 1) + "%"; }

std::optional<float> parsePercent(const juce::String &text, float minimum, float maximum) {
    return parseClamped(normalised(text), {"%"}, minimum, maximum);
}

juce::String frequencyText(double hz) {
    return hz >= 1000.0 ? juce::String(juce::roundToInt(hz / 1000.0)) + " kHz"
                        : juce::String(juce::roundToInt(hz)) + " Hz";
}

juce::StringArray frequencyLabels(const std::vector<double> &positionsHz) {
    juce::StringArray labels;
    for (const double hz : positionsHz)
        labels.add(frequencyText(hz));
    return labels;
}

// Snaps to the choice nearest on a log scale. A bare number is read in the unit the choices are
// shown in, except that a number of 1000 or more is always Hz ("8" and "8000" both mean 8 kHz).
std::optional<int> parseFrequencyChoice(const juce::String &text,
                                        const std::vector<double> &positionsHz) {
    if (positionsHz.empty())
        return std::nullopt;
    auto body = normalised(text);
    double multiplier = 1.0;
    if (stripSuffix(body, "khz") || stripSuffix(body, "k"))
        multiplier = 1000.0;
    else if (!stripSuffix(body, "hz")) {
        const bool shownInKhz = *std::min_element(positionsHz.begin(), positionsHz.end()) >= 1000.0;
        const auto bare = parseNumber(body);
        if (shownInKhz && bare && std::abs(*bare) < 1000.0)
            multiplier = 1000.0;
    }
    const auto number = parseNumber(body);
    if (!number)
        return std::nullopt;
    const double logHz = std::log(std::max(*number * multiplier, 1.0));
    const auto distance = [logHz](double hz) { return std::abs(std::log(hz) - logHz); };
    const auto nearest =
        std::min_element(positionsHz.begin(), positionsHz.end(),
                         [&](double a, double b) { return distance(a) < distance(b); });
    return static_cast<int>(nearest - positionsHz.begin());
}

std::optional<bool> parseSwitch(const juce::String &text, const juce::String &whenTrue,
                                const juce::String &whenFalse) {
    const auto body = normalised(text);
    if (body == normalised(whenTrue))
        return true;
    if (body == normalised(whenFalse))
        return false;
    if (body == "on" || body == "true" || body == "yes" || body == "1")
        return true;
    if (body == "off" || body == "false" || body == "no" || body == "0")
        return false;
    return std::nullopt;
}

juce::AudioParameterFloatAttributes dialAttributes(float minimum, float maximum,
                                                   float defaultValue) {
    return juce::AudioParameterFloatAttributes{}
        .withStringFromValueFunction([](float value, int) { return dialText(value); })
        .withValueFromStringFunction([=](const juce::String &text) {
            return parseDial(text, minimum, maximum).value_or(defaultValue);
        });
}

juce::AudioParameterFloatAttributes gainDbAttributes(float minimumDb, float maximumDb,
                                                     float defaultDb) {
    return juce::AudioParameterFloatAttributes{}
        .withStringFromValueFunction([](float value, int) { return gainDbText(value); })
        .withValueFromStringFunction([=](const juce::String &text) {
            return parseGainDb(text, minimumDb, maximumDb).value_or(defaultDb);
        });
}

juce::AudioParameterFloatAttributes percentAttributes(float minimum, float maximum,
                                                      float defaultPercent) {
    return juce::AudioParameterFloatAttributes{}
        .withStringFromValueFunction([](float value, int) { return percentText(value); })
        .withValueFromStringFunction([=](const juce::String &text) {
            return parsePercent(text, minimum, maximum).value_or(defaultPercent);
        });
}

juce::AudioParameterChoiceAttributes frequencyChoiceAttributes(std::vector<double> positionsHz,
                                                               int defaultIndex) {
    return juce::AudioParameterChoiceAttributes{}.withValueFromStringFunction(
        [positions = std::move(positionsHz), defaultIndex](const juce::String &text) {
            return parseFrequencyChoice(text, positions).value_or(defaultIndex);
        });
}

juce::AudioParameterBoolAttributes switchAttributes(juce::String whenTrue, juce::String whenFalse,
                                                    bool defaultValue) {
    return juce::AudioParameterBoolAttributes{}
        .withStringFromValueFunction(
            [=](bool value, int) { return value ? whenTrue : whenFalse; })
        .withValueFromStringFunction([=](const juce::String &text) {
            return parseSwitch(text, whenTrue, whenFalse).value_or(defaultValue);
        });
}

} // namespace analog::parameters
