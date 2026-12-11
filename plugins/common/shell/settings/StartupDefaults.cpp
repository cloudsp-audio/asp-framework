#include "StartupDefaults.h"

#include "../oversampling/OversamplingState.h"

#include <cmath>

namespace analog::settings {

namespace {

constexpr const char *realtimeFactorKey = "startup.os_realtime_factor";
constexpr const char *offlineFactorKey = "startup.os_offline_factor";
constexpr const char *phaseKey = "startup.os_phase";
constexpr const char *offlinePhaseKey = "startup.os_offline_phase";
constexpr const char *uiScaleKey = "startup.ui_scale_percent";
constexpr const char *gpuStartupKey = "startup.gpu_acceleration";
constexpr const char *animationsStartupKey = "startup.animations";

constexpr int uiScaleChoices[] = {75, 85, 100, 150, 200};
constexpr double missing = -1.0e9;

std::optional<shared::OversamplingFactor> readFactor(UserSettings &settings, const char *key) {
    return oversampling::factorFromNumber(settings.getNumber(key, missing));
}

std::optional<int> readUiScale(UserSettings &settings) {
    const double value = settings.getNumber(uiScaleKey, missing);
    if (value != std::floor(value) || std::abs(value) > 1.0e6)
        return std::nullopt;
    const int percent = static_cast<int>(value);
    return StartupDefaults::isValidUiScalePercent(percent) ? std::optional<int>(percent)
                                                           : std::nullopt;
}

std::optional<bool> readFlag(UserSettings &settings, const char *key) {
    const bool whenMissingFalse = settings.getBool(key, false);
    const bool whenMissingTrue = settings.getBool(key, true);
    if (whenMissingFalse != whenMissingTrue)
        return std::nullopt;
    return whenMissingTrue;
}

void addFactor(juce::NamedValueSet &values, const char *key,
               const std::optional<shared::OversamplingFactor> &factor) {
    if (factor.has_value())
        values.set(key, static_cast<double>(shared::factorValue(*factor)));
}

} // namespace

bool StartupDefaults::isValidUiScalePercent(int percent) {
    for (const int choice : uiScaleChoices)
        if (choice == percent)
            return true;
    return false;
}

StartupDefaults StartupDefaults::load(UserSettings &settings) {
    StartupDefaults defaults;
    defaults.realtimeFactor = readFactor(settings, realtimeFactorKey);
    defaults.offlineFactor = readFactor(settings, offlineFactorKey);
    defaults.phase = oversampling::phaseFromToken(settings.getString(phaseKey));
    // Files from before the Online/Offline phase split hold only the shared startup.os_phase.
    defaults.offlinePhase = oversampling::phaseFromToken(settings.getString(offlinePhaseKey));
    if (!defaults.offlinePhase.has_value())
        defaults.offlinePhase = defaults.phase;
    defaults.uiScalePercent = readUiScale(settings);
    defaults.gpuAcceleration = readFlag(settings, gpuStartupKey);
    defaults.animations = readFlag(settings, animationsStartupKey);
    return defaults;
}

bool StartupDefaults::save(UserSettings &settings) const {
    juce::NamedValueSet values;
    addFactor(values, realtimeFactorKey, realtimeFactor);
    addFactor(values, offlineFactorKey, offlineFactor);
    if (phase.has_value())
        values.set(phaseKey, juce::String(oversampling::tokenOf(*phase)));
    if (offlinePhase.has_value())
        values.set(offlinePhaseKey, juce::String(oversampling::tokenOf(*offlinePhase)));
    if (uiScalePercent.has_value() && isValidUiScalePercent(*uiScalePercent))
        values.set(uiScaleKey, static_cast<double>(*uiScalePercent));
    if (gpuAcceleration.has_value())
        values.set(gpuStartupKey, *gpuAcceleration);
    if (animations.has_value())
        values.set(animationsStartupKey, *animations);
    return settings.setValues(values);
}

} // namespace analog::settings
