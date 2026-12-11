// spec §4 S1: input transformer as ideal 1:n transformer plus resistive source and termination.
#include "components/transformer/TransformerSourceBranch.h"

#include <cmath>

namespace analog::transformer {

namespace {

constexpr double maxGeneratorOhms = 100000.0;
constexpr double maxTurnsRatio = 100.0;

// Written so that NaN fails every comparison and is rejected.
bool isInClosedRange(double value, double low, double high) noexcept {
    return value >= low && value <= high;
}

} // namespace

bool isValid(const TransformerSourceParams &params) noexcept {
    const bool generatorOk = isInClosedRange(params.generatorOhms, 0.0, maxGeneratorOhms);
    const bool ratioOk = params.turnsRatio > 0.0 && params.turnsRatio <= maxTurnsRatio;
    const bool terminationOk = params.terminationOhms > 0.0;
    return generatorOk && ratioOk && terminationOk;
}

// emfGain = n*Rt / (n^2*Rg + Rt), seriesOhms = (n^2*Rg) || Rt.
TheveninSource computeTheveninSource(const TransformerSourceParams &params) noexcept {
    const double ratio = params.turnsRatio;
    const double reflectedGeneratorOhms = ratio * ratio * params.generatorOhms;
    const double terminationOhms = params.terminationOhms;

    // Unterminated: the limits are taken explicitly to avoid inf/inf.
    if (std::isinf(terminationOhms))
        return {ratio, reflectedGeneratorOhms};

    // Exactly 1 when Rg = 0, so emfGain is exactly n there.
    const double terminationShare = terminationOhms / (reflectedGeneratorOhms + terminationOhms);
    return {ratio * terminationShare, reflectedGeneratorOhms * terminationShare};
}

} // namespace analog::transformer
