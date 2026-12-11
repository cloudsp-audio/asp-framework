#pragma once

// Plan shared/oversampling-phase-modes, T04 (D-047): the x_os_phase choices and the
// (factor, phase) setting that keys the oversampled instances.

#include "dsp/oversampling/OversamplingFactor.h"

#include <array>
#include <cstddef>

namespace analog::shared {

// ZeroLatency: HIIR polyphase IIR halfbands. LinearPhase: symmetric FIR halfbands (D-048).
enum class OversamplingPhase : int { ZeroLatency = 0, LinearPhase = 1 };

inline constexpr std::array<OversamplingPhase, 2> allOversamplingPhases = {
    OversamplingPhase::ZeroLatency, OversamplingPhase::LinearPhase};

constexpr int choiceIndexOf(OversamplingPhase phase) noexcept { return static_cast<int>(phase); }

// Out-of-range indices are clamped to 0..1.
constexpr OversamplingPhase phaseFromChoiceIndex(int index) noexcept {
    const int last = static_cast<int>(allOversamplingPhases.size()) - 1;
    const int clamped = index < 0 ? 0 : (index > last ? last : index);
    return allOversamplingPhases[static_cast<std::size_t>(clamped)];
}

struct OversamplingSetting {
    OversamplingFactor factor = OversamplingFactor::x1;
    OversamplingPhase phase = OversamplingPhase::ZeroLatency;

    friend constexpr bool operator==(const OversamplingSetting &,
                                     const OversamplingSetting &) noexcept = default;
};

} // namespace analog::shared
