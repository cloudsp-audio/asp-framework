#pragma once

#include "dsp/oversampling/OversamplingPhase.h"

#include <juce_core/juce_core.h>

#include <optional>

// The oversampling settings are state properties, not host parameters (naming D5). Factors are
// stored as the factor itself (1, 2, 4, ...) and the phase as a token, never a choice index.
namespace analog::oversampling {

inline constexpr const char *realtimeFactorKey = "x_os_realtime_factor";
inline constexpr const char *offlineFactorKey = "x_os_offline_factor";
// x_os_phase was shared by both modes; it is now the Online (real-time) phase only.
inline constexpr const char *phaseKey = "x_os_phase";
inline constexpr const char *offlinePhaseKey = "x_os_offline_phase";

inline constexpr auto defaultRealtimeFactor = shared::OversamplingFactor::x1;
inline constexpr auto defaultOfflineFactor = shared::OversamplingFactor::x4;
inline constexpr auto defaultPhase = shared::OversamplingPhase::ZeroLatency;
inline constexpr auto defaultOfflinePhase = shared::OversamplingPhase::ZeroLatency;

inline juce::String tokenOf(shared::OversamplingPhase phase) {
    return phase == shared::OversamplingPhase::LinearPhase ? "linear_phase" : "zero_latency";
}

inline std::optional<shared::OversamplingPhase> phaseFromToken(const juce::String &token) {
    for (const auto phase : shared::allOversamplingPhases)
        if (token == tokenOf(phase))
            return phase;
    return std::nullopt;
}

// Session XML gives the stored number back as text, so both forms are accepted. A factor above
// this build's highest one reads as the highest.
inline std::optional<shared::OversamplingFactor> factorFromNumber(const juce::var &stored) {
    const double value =
        stored.isString() ? stored.toString().getDoubleValue() : static_cast<double>(stored);
    for (const int number : {1, 2, 4, 8, 16})
        if (value == number)
            return shared::clampedToMax(static_cast<shared::OversamplingFactor>(number));
    return std::nullopt;
}

} // namespace analog::oversampling
