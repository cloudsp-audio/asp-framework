#include "dsp/oversampling/OversamplingDesign.h"

#include "dsp/oversampling/HalfbandBackend.h"
#include "dsp/oversampling/LinearPhaseCoefficients.h"

#include "hiir/coef/C2x.h"
#include "hiir/coef/C4x.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace analog::shared {
namespace {

// Plan "Filters" table: 2x uses C2x125; 4x and up share the C4x120 front end.
using TwoXOnly = hiir::coef::C2x125::X2;
using Stage0 = hiir::coef::C4x120::X2;
using Stage1 = hiir::coef::C4x120::X4;
static_assert(TwoXOnly::_nbr_coef == stageCoefficientCounts[0]);
static_assert(Stage0::_nbr_coef == stageCoefficientCounts[0]);
static_assert(Stage1::_nbr_coef == stageCoefficientCounts[1]);

// Below this, 2x/4x (integer by HIIR's design, about 1e-6 off in double) count as integer.
constexpr double integerDelayTolerance = 1.0e-3;

// Phase delay, in samples at the stage's high rate, of the polyphase halfband
// H(z) = (A0(z^2) + z^-1 A1(z^2)) / 2 with first-order allpasses (a + z^-2) / (1 + a z^-2).
// In the passband both branches are unit-magnitude and in phase, so arg H is the mean of the two
// branch phases, which only needs the sum over all coefficients, whatever branch each is in.
double halfbandPhaseDelay(std::span<const double> coefs, double omega) noexcept {
    const auto count = static_cast<double>(coefs.size());
    double allpassTerm = 0.0;
    if (omega < 1.0e-9) {
        for (const double a : coefs) {
            allpassTerm += 2.0 * a / (1.0 + a);
        }
    } else {
        const double twoOmega = 2.0 * omega;
        for (const double a : coefs) {
            allpassTerm += std::atan2(a * std::sin(twoOmega), 1.0 + a * std::cos(twoOmega));
        }
        allpassTerm /= omega;
    }
    return count + 0.5 - allpassTerm;
}

template <int NC> constexpr double implementationDelay() noexcept {
    return static_cast<double>(HalfbandUp<NC>::_delay) +
           static_cast<double>(HalfbandDown<NC>::_delay);
}

double stageImplementationDelay(int stage) noexcept {
    switch (stage) {
    case 0:
        return implementationDelay<stageCoefficientCounts[0]>();
    case 1:
        return implementationDelay<stageCoefficientCounts[1]>();
    default:
        return 0.0;
    }
}

// Up + down delay of linear-phase stage `stage`, L-1 = 4 x (side taps) - 2 samples at the stage's
// high rate, in top-rate samples of a factor with topRateRatio = N.
int linearStageRoundTripTopRate(int stage, int topRateRatio) noexcept {
    const auto sideTaps =
        static_cast<int>(linearPhaseStageTaps(maxOversamplingFactor, stage).size());
    return (4 * sideTaps - 2) * (topRateRatio >> (stage + 1));
}

int linearRoundTripTopRate(OversamplingFactor factor) noexcept {
    int delay = 0;
    for (int stage = 0; stage < stageCount(factor); ++stage) {
        delay += linearStageRoundTripTopRate(stage, factorValue(factor));
    }
    return delay;
}

} // namespace

std::span<const double> linearPhaseStageTaps(OversamplingFactor factor, int stage) noexcept {
    if (stage < 0 || stage >= stageCount(factor)) {
        return {};
    }
    switch (stage) {
    case 0:
        return linearPhaseStage0;
    case 1:
        return linearPhaseStage1;
    default:
        return {};
    }
}

std::span<const double> stageCoefficients(OversamplingFactor factor, int stage) noexcept {
    if (stage < 0 || stage >= stageCount(factor)) {
        return {};
    }
    if (factor == OversamplingFactor::x2) {
        return TwoXOnly::_coef_list;
    }
    switch (stage) {
    case 0:
        return Stage0::_coef_list;
    case 1:
        return Stage1::_coef_list;
    default:
        return {};
    }
}

double filterRoundTripDelay(OversamplingFactor factor, double fractionOfBaseRate) noexcept {
    double delay = 0.0;
    for (int stage = 0; stage < stageCount(factor); ++stage) {
        const double highRateRatio = static_cast<double>(2 << stage); // stage's high rate / base
        const double omega = 2.0 * std::numbers::pi * fractionOfBaseRate / highRateRatio;
        const double upAndDown = 2.0 * halfbandPhaseDelay(stageCoefficients(factor, stage), omega) +
                                 stageImplementationDelay(stage);
        delay += upAndDown / highRateRatio;
    }
    return delay;
}

double filterRoundTripDelay(OversamplingFactor factor, OversamplingPhase phase,
                            double fractionOfBaseRate) noexcept {
    if (phase == OversamplingPhase::LinearPhase) {
        return static_cast<double>(linearRoundTripTopRate(factor)) /
               static_cast<double>(factorValue(factor));
    }
    return filterRoundTripDelay(factor, fractionOfBaseRate);
}

// Plan "Latency: rounding and measurement rule": a top-rate pad p (0..N-1) brings the delay at
// latencyReferenceFrequency as close as it can to the smallest integer at or above it.
FactorLatency computeFactorLatency(OversamplingFactor factor,
                                   int deviceLatencyAtFactorSamples) noexcept {
    const int n = factorValue(factor);
    const int deviceLatency = std::max(deviceLatencyAtFactorSamples, 0);
    if (n == 1) {
        return {0, deviceLatency};
    }
    const double delay = filterRoundTripDelay(factor, latencyReferenceFrequency) +
                         static_cast<double>(deviceLatency) / static_cast<double>(n);
    const double target = std::ceil(delay - integerDelayTolerance);
    const auto pad = static_cast<int>(std::lround((target - delay) * static_cast<double>(n)));
    return {std::clamp(pad, 0, n - 1), static_cast<int>(target)};
}

// Plan shared/oversampling-phase-modes T06 (D-048): the filters' delay plus the device's is a whole
// number D of top-rate samples; report ceil(D / N) and pad the difference (0..N-1) at the top rate.
FactorLatency computeFactorLatency(OversamplingFactor factor, OversamplingPhase phase,
                                   int deviceLatencyAtFactorSamples) noexcept {
    if (phase == OversamplingPhase::ZeroLatency) {
        return computeFactorLatency(factor, deviceLatencyAtFactorSamples);
    }
    const int n = factorValue(factor);
    const int topRateDelay =
        linearRoundTripTopRate(factor) + std::max(deviceLatencyAtFactorSamples, 0);
    const int baseSamples = (topRateDelay + n - 1) / n;
    return {baseSamples * n - topRateDelay, baseSamples};
}

} // namespace analog::shared
