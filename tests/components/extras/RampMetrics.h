#pragma once

// Smoothing metrics shared by the GainTrim and DryWetMix tests: the shape of a parameter's
// per-sample trajectory after a step request at sample `start`.
//
// Step bound (chosen by dsp-tester): no single-sample move may exceed kStepBoundTimesN / N of the
// whole step, N = the smoothing time in samples. A linear ramp moves 1/N per sample; a dB-linear
// gain ramp across 48 dB about 5.5/N at its end; a one-pole that settles to 0.01 dB within N about
// 6.8/N at its start. A hard step (zipper) is 1, N / 8 times over the bound.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <functional>
#include <vector>

namespace analog_test {

inline constexpr double kStepBoundTimesN = 8.0;

using WithinTolerance = std::function<bool(double value, double target)>;

struct RampShape {
    bool settledBeforeStep = true;
    // Samples from `start` until the trajectory is within tolerance of `to` for good; -1 if never.
    long long settleSamples = -1;
    bool settledAtHalf = false;
    double largestStepFraction = 0.0;
    double overshoot = 0.0;
};

inline double smoothingSamples(double sampleRate, double smoothingMs) {
    return sampleRate * smoothingMs / 1000.0;
}

// Latest sample by which the ramp must be within tolerance: the smoothing time, rounded up, plus
// one sample for where the ramp's first step lands.
inline long long settleDeadline(double sampleRate, double smoothingMs) {
    return static_cast<long long>(std::ceil(smoothingSamples(sampleRate, smoothingMs))) + 1;
}

inline RampShape analyzeRamp(const std::vector<double> &trajectory, std::size_t start, double from,
                             double to, double sampleRate, double smoothingMs,
                             const WithinTolerance &within) {
    RampShape shape;
    for (std::size_t i = 0; i < start && i < trajectory.size(); ++i)
        if (!within(trajectory[i], from))
            shape.settledBeforeStep = false;

    long long lastOutside = -1;
    for (std::size_t i = start; i < trajectory.size(); ++i)
        if (!within(trajectory[i], to))
            lastOutside = static_cast<long long>(i);
    if (!trajectory.empty() && lastOutside + 1 < static_cast<long long>(trajectory.size()))
        shape.settleSamples =
            lastOutside < static_cast<long long>(start) ? 0
                                                        : lastOutside + 1 -
                                                              static_cast<long long>(start);

    const auto half = start + static_cast<std::size_t>(smoothingSamples(sampleRate, smoothingMs) / 2);
    shape.settledAtHalf = half < trajectory.size() && within(trajectory[half], to);

    const double span = std::abs(to - from);
    const double lo = std::min(from, to);
    const double hi = std::max(from, to);
    for (std::size_t i = std::max<std::size_t>(start, 1); i < trajectory.size(); ++i) {
        if (span > 0.0) {
            const double fraction = std::abs(trajectory[i] - trajectory[i - 1]) / span;
            if (!(fraction <= shape.largestStepFraction))
                shape.largestStepFraction = fraction;
        }
    }
    for (std::size_t i = start; i < trajectory.size(); ++i) {
        const double outside = std::max({0.0, trajectory[i] - hi, lo - trajectory[i]});
        if (!(outside <= shape.overshoot))
            shape.overshoot = outside;
    }
    return shape;
}

} // namespace analog_test
