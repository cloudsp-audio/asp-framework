#pragma once

// Plan shared/online-offline-oversampling, T02: per-factor halfband coefficient sets ("Filters"
// table) and the integer latency rule ("Latency: rounding and measurement rule").

#include "dsp/oversampling/OversamplingFactor.h"
#include "dsp/oversampling/OversamplingPhase.h"

#include <array>
#include <span>

namespace analog::shared {

// Coefficient count of each stage (stage 0 = base<->2x). The same for every factor that has the
// stage, so the Oversampler can pick HalfbandUp/Down<N> at compile time.
inline constexpr std::array stageCoefficientCounts = {
    10,
    4,
};

inline constexpr int maxStageCount = static_cast<int>(stageCoefficientCounts.size());

// Empty span if the factor has no such stage.
[[nodiscard]] std::span<const double> stageCoefficients(OversamplingFactor factor,
                                                        int stage) noexcept;

// Plan shared/oversampling-phase-modes T06 (D-048): the linear-phase FIR stage taps
// (LinearPhaseCoefficients.h), the same tables for every factor that has the stage. Empty span if
// the factor has no such stage.
[[nodiscard]] std::span<const double> linearPhaseStageTaps(OversamplingFactor factor,
                                                           int stage) noexcept;

// Fraction of the base rate at which latency is rounded (4 kHz at 44.1 kHz, HIIR's design point).
inline constexpr double latencyReferenceFrequency = 4000.0 / 44100.0;

// Up + down phase delay of all stages, in base-rate samples, including each HIIR class's _delay.
// Meaningful from 0 up to the passband edge (about 0.458 of the base rate).
[[nodiscard]] double filterRoundTripDelay(OversamplingFactor factor,
                                          double fractionOfBaseRate) noexcept;
// ZeroLatency: as above. LinearPhase: sum of (L-1) high-rate samples per stage, the same at every
// frequency.
[[nodiscard]] double filterRoundTripDelay(OversamplingFactor factor, OversamplingPhase phase,
                                          double fractionOfBaseRate) noexcept;

struct FactorLatency {
    int topRatePadSamples; // 0..N-1, at N x the base rate, inside the oversampled region
    int baseSamples;       // latency reported for this factor, base-rate samples
};

// deviceLatencyAtFactorSamples: the wrapped device's own latency at N x the base rate.
[[nodiscard]] FactorLatency computeFactorLatency(OversamplingFactor factor,
                                                 int deviceLatencyAtFactorSamples) noexcept;
// ZeroLatency: as above. LinearPhase: every stage delay is a whole number of top-rate samples, so
// the pad makes the total an exact integer at the base rate and the added phase is zero.
[[nodiscard]] FactorLatency computeFactorLatency(OversamplingFactor factor, OversamplingPhase phase,
                                                 int deviceLatencyAtFactorSamples) noexcept;

} // namespace analog::shared
