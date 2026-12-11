#pragma once

// Plan shared/online-offline-oversampling, T02: the oversampling factors (D-043: powers of two from
// 1x) and their choice-list indices, shared by x_quality and x_quality_render.

#include <array>
#include <cstddef>

// The highest factor a build offers; set by the CMake cache variable ANALOG_MAX_OVERSAMPLING.
#ifndef ANALOG_MAX_OVERSAMPLING
#define ANALOG_MAX_OVERSAMPLING 4
#endif

namespace analog::shared {

enum class OversamplingFactor : int {
    x1 = 1,
    x2 = 2,
    x4 = 4,
};

constexpr int factorValue(OversamplingFactor factor) noexcept { return static_cast<int>(factor); }

// Number of cascaded 2x stages; also the factor's index in the choice list.
constexpr int stageCount(OversamplingFactor factor) noexcept {
    switch (factor) {
    case OversamplingFactor::x1:
        return 0;
    case OversamplingFactor::x2:
        return 1;
    case OversamplingFactor::x4:
        return 2;
    }
    return 0;
}

// Values that are not a factor of this build have no stages.
static_assert(stageCount(static_cast<OversamplingFactor>(ANALOG_MAX_OVERSAMPLING)) >= 2,
              "ANALOG_MAX_OVERSAMPLING must be one of the factors above, 4 or higher");

inline constexpr auto maxOversamplingFactor =
    static_cast<OversamplingFactor>(ANALOG_MAX_OVERSAMPLING);

// 1x up to maxOversamplingFactor.
inline constexpr auto allOversamplingFactors = [] {
    std::array<OversamplingFactor, stageCount(maxOversamplingFactor) + 1> factors{};
    for (std::size_t i = 0; i < factors.size(); ++i) {
        factors[i] = static_cast<OversamplingFactor>(1 << i);
    }
    return factors;
}();

constexpr OversamplingFactor clampedToMax(OversamplingFactor factor) noexcept {
    return factorValue(factor) > factorValue(maxOversamplingFactor) ? maxOversamplingFactor
                                                                    : factor;
}

constexpr int choiceIndexOf(OversamplingFactor factor) noexcept { return stageCount(factor); }

// Out-of-range indices are clamped to the list.
constexpr OversamplingFactor factorFromChoiceIndex(int index) noexcept {
    const int last = static_cast<int>(allOversamplingFactors.size()) - 1;
    const int clamped = index < 0 ? 0 : (index > last ? last : index);
    return allOversamplingFactors[static_cast<std::size_t>(clamped)];
}

} // namespace analog::shared
