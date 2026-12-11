#pragma once

// Plan shared/online-offline-oversampling T07: block schedules with forced cut points, and the
// two switch metrics used by the LatencyPad and OversampledDevice tests.
//
// Click metrics (chosen by dsp-tester, plan T07 "discontinuity metric chosen by dsp-tester"):
// - Fade-law residual: the switched output against the documented equal-gain (linear) crossfade
//   of the outgoing path and the incoming path. Catches hard cuts, gaps, wrong timing and
//   misalignment.
// - Click level (envelope excess): how far the switched output goes outside the envelope of
//   reference outputs that never switched. Catches anything neither path would produce (reset
//   transients, an unsettled warm-up, a wrong gain).

#include "common/DeviceHarness.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace analog_test {

// Splits blocks so that every cut inside the signal starts a block. Empty blocks are kept.
inline BlockSchedule splitAt(const BlockSchedule &schedule, std::vector<std::size_t> cuts) {
    std::sort(cuts.begin(), cuts.end());
    BlockSchedule out;
    std::size_t position = 0;
    auto next = cuts.begin();
    for (const int size : schedule) {
        auto remaining = static_cast<std::size_t>(std::max(size, 0));
        if (remaining == 0)
            out.push_back(0);
        while (remaining > 0) {
            while (next != cuts.end() && *next <= position)
                ++next;
            const std::size_t room =
                next == cuts.end() ? remaining : std::min(remaining, *next - position);
            out.push_back(static_cast<int>(room));
            position += room;
            remaining -= room;
        }
    }
    return out;
}

struct Excess {
    double peak = 0.0;
    std::size_t channel = 0;
    std::size_t index = 0;
};

inline Excess envelopeExcess(const Buffer &y, const std::vector<const Buffer *> &references,
                             std::size_t from, std::size_t to) {
    Excess worst;
    for (std::size_t c = 0; c < y.size(); ++c) {
        const std::size_t end = std::min(to, y[c].size());
        for (std::size_t i = from; i < end; ++i) {
            double lo = 1.0e300;
            double hi = -1.0e300;
            for (const Buffer *reference : references) {
                const double value = (*reference)[c][i];
                lo = std::min(lo, value);
                hi = std::max(hi, value);
            }
            const double sample = y[c][i];
            const double excess = std::max({0.0, lo - sample, sample - hi});
            if (!(excess <= worst.peak))
                worst = {excess, c, i};
        }
    }
    return worst;
}

// Equal-gain linear crossfade from `outgoing` to `incoming` (both indexed like the output):
// outgoing before `start`, gain (k + 1) / fade on sample k of the fade, incoming after it. The
// gain is computed in float, as the documented law states it.
inline Buffer crossfadeLaw(const Buffer &outgoing, const Buffer &incoming, std::size_t start,
                           std::size_t fade) {
    Buffer out = outgoing;
    for (std::size_t c = 0; c < out.size(); ++c)
        for (std::size_t i = start; i < out[c].size(); ++i) {
            const std::size_t k = i - start;
            if (k >= fade) {
                out[c][i] = incoming[c][i];
                continue;
            }
            const float gain = static_cast<float>(k + 1) / static_cast<float>(fade);
            out[c][i] = (1.0f - gain) * outgoing[c][i] + gain * incoming[c][i];
        }
    return out;
}

// input[start:], every channel.
inline Buffer tailFrom(const Buffer &input, std::size_t start) {
    Buffer out;
    for (const Channel &channel : input)
        out.emplace_back(channel.begin() + static_cast<std::ptrdiff_t>(start), channel.end());
    return out;
}

// x placed at `start` in a zero buffer of `length` samples (x is cut at the end).
inline Buffer placedAt(const Buffer &x, std::size_t start, std::size_t length) {
    Buffer out;
    for (const Channel &channel : x) {
        Channel placed(length, 0.0f);
        for (std::size_t i = 0; i < channel.size() && start + i < length; ++i)
            placed[start + i] = channel[i];
        out.push_back(std::move(placed));
    }
    return out;
}

inline double maxAbsDifferenceIn(const Buffer &a, const Buffer &b, std::size_t from,
                                 std::size_t to) {
    double worst = 0.0;
    for (std::size_t c = 0; c < a.size(); ++c) {
        const std::size_t end = std::min({to, a[c].size(), b[c].size()});
        for (std::size_t i = from; i < end; ++i) {
            const double difference =
                std::abs(static_cast<double>(a[c][i]) - static_cast<double>(b[c][i]));
            if (!(difference <= worst))
                worst = difference;
        }
    }
    return worst;
}

inline bool bitIdenticalIn(const Buffer &a, const Buffer &b, std::size_t from, std::size_t to) {
    for (std::size_t c = 0; c < a.size(); ++c) {
        const std::size_t end = std::min({to, a[c].size(), b[c].size()});
        for (std::size_t i = from; i < end; ++i)
            if (std::bit_cast<std::uint32_t>(a[c][i]) != std::bit_cast<std::uint32_t>(b[c][i]))
                return false;
    }
    return true;
}

// dBFS for reports; exact 0 prints as -inf.
inline double toDb(double gain) { return gain > 0.0 ? gainToDb(gain) : -INFINITY; }

} // namespace analog_test
