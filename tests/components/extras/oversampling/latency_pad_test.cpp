// Plan shared/online-offline-oversampling T07: LatencyPad alone (T05 "Done when": pad_alignment
// and pad_change). The wrapper-level pad_alignment checks are in oversampled_device_test.cpp.
#include "common/AllocationCounter.h"
#include "common/DeviceHarness.h"
#include "components/extras/oversampling/SwitchHarness.h"
#include "dsp/LatencyPad.h"

#include <catch2/catch_get_random_seed.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <set>
#include <vector>

using analog::shared::LatencyPad;
using namespace analog_test;

namespace {

const double kNullTolerance = dbToGain(-120.0); // dsp-metrics optimization null tolerance
constexpr double kRate = 48000.0;

std::uint64_t padSeed() { return 0x7407ull ^ Catch::getSeed(); }

struct DelayRequest {
    std::size_t at;
    int delay;
};

struct PadRun {
    Buffer output;
    std::size_t allocations = 0;
};

// Requests are applied before the block that starts at their position.
PadRun renderPad(LatencyPad &pad, const Buffer &input, const BlockSchedule &schedule,
                 std::vector<DelayRequest> requests) {
    std::stable_sort(requests.begin(), requests.end(),
                     [](const DelayRequest &a, const DelayRequest &b) { return a.at < b.at; });
    std::vector<std::size_t> cuts;
    for (const DelayRequest &request : requests)
        cuts.push_back(request.at);
    PadRun run{input, 0};
    std::size_t position = 0;
    std::size_t next = 0;
    for (const int size : splitAt(schedule, cuts)) {
        std::array<float *, 2> pointers{};
        for (std::size_t c = 0; c < run.output.size(); ++c)
            pointers[c] = run.output[c].data() + position;
        AllocationScope scope;
        while (next < requests.size() && requests[next].at == position)
            pad.setDelay(requests[next++].delay);
        pad.process(pointers.data(), static_cast<int>(run.output.size()), size);
        run.allocations += scope.count();
        position += static_cast<std::size_t>(size);
    }
    return run;
}

Buffer delayedBy(const Buffer &input, int delay) {
    Buffer out;
    for (const Channel &channel : input) {
        Channel shifted(channel.size(), 0.0f);
        for (std::size_t i = static_cast<std::size_t>(delay); i < channel.size(); ++i)
            shifted[i] = channel[i - static_cast<std::size_t>(delay)];
        out.push_back(std::move(shifted));
    }
    return out;
}

Buffer sineSignal(Rng &rng, int channels) {
    const double level = dbToGain(-6.0 + rng.uniform(-3.0, 3.0));
    const double frequency = 1000.0 * rng.uniform(0.97, 1.03);
    Buffer out;
    for (int c = 0; c < channels; ++c)
        out.push_back(sine(kRate, samplesFor(kRate, 0.5), frequency, level, 0.7 * c));
    return out;
}

void prepareAt(LatencyPad &pad, int maxDelay, int maxBlock, int channels, int fade, int delay) {
    pad.prepare(maxDelay, maxBlock, channels, fade);
    pad.setDelay(delay);
    pad.reset();
}

} // namespace

TEST_CASE("pad_alignment: a set delay is an exact integer delay at any block split",
          "[pad_alignment]") {
    const std::uint64_t seed = padSeed();
    INFO("seed " << seed);
    Rng rng(seed);
    const int randomMax = rng.uniformInt(1, 5000);
    for (const int maxDelay : {0, 6, 37, 3000, randomMax}) {
        for (const int maxBlock : {1, 64, 512}) {
            for (const int channels : {1, 2}) {
                const Buffer input = programSignal(kRate, channels, seed + 11);
                const std::size_t length = lengthOf(input);
                std::set<int> delays{0, 1, maxDelay, rng.uniformInt(0, maxDelay)};
                std::vector<BlockSchedule> schedules{fixedSchedule(length, 7),
                                                     fixedSchedule(length, maxBlock),
                                                     fixedSchedule(length, 3 * maxBlock + 1),
                                                     randomSchedule(length, 2 * maxBlock, seed)};
                if (maxBlock <= 64)
                    schedules.push_back(fixedSchedule(length, 1));
                for (const int delay : delays) {
                    const int clamped = std::min(delay, maxDelay);
                    const Buffer expected = delayedBy(input, clamped);
                    for (const BlockSchedule &schedule : schedules) {
                        INFO("maxDelay " << maxDelay << ", maxBlock " << maxBlock << ", channels "
                                         << channels << ", delay " << delay << ", first block "
                                         << schedule.front());
                        LatencyPad pad;
                        prepareAt(pad, maxDelay, maxBlock, channels, rng.uniformInt(0, 2000),
                                  delay);
                        CHECK(pad.delay() == clamped);
                        const PadRun run = renderPad(pad, input, schedule, {});
                        INFO(describeDifference(expected, run.output));
                        CHECK(bitIdentical(expected, run.output));
                        CHECK(run.allocations == 0u);
                    }
                }
            }
        }
    }
}

TEST_CASE("pad_alignment: clamping, re-prepare and channel handling", "[pad_alignment]") {
    const std::uint64_t seed = padSeed();
    INFO("seed " << seed);

    SECTION("setDelay clamps to 0..max") {
        LatencyPad pad;
        pad.prepare(10, 64, 2, 32);
        pad.setDelay(25);
        CHECK(pad.delay() == 10);
        pad.setDelay(-4);
        CHECK(pad.delay() == 0);
    }

    SECTION("re-prepare keeps the request clamped to the new maximum and clears the state") {
        LatencyPad pad;
        prepareAt(pad, 20, 64, 1, 50, 8);
        const Buffer input = programSignal(kRate, 1, seed + 1);
        renderPad(pad, input, fixedSchedule(lengthOf(input), 64), {});
        pad.prepare(5, 64, 1, 50);
        CHECK(pad.delay() == 5);
        const PadRun run = renderPad(pad, input, fixedSchedule(lengthOf(input), 64), {});
        INFO(describeDifference(delayedBy(input, 5), run.output));
        CHECK(bitIdentical(delayedBy(input, 5), run.output));
    }

    SECTION("prepared channels that are not processed are fed silence and stay aligned") {
        constexpr int kDelay = 7;
        const Buffer input = programSignal(kRate, 2, seed + 2);
        const std::size_t length = lengthOf(input);
        const std::size_t monoFrom = length / 3;
        const std::size_t monoTo = 2 * length / 3;
        LatencyPad pad;
        prepareAt(pad, 12, 64, 2, 16, kDelay);
        Buffer io = input;
        for (std::size_t position = 0; position < length;) {
            const std::size_t end = position < monoFrom ? monoFrom
                                    : position < monoTo ? monoTo
                                                        : length;
            const std::size_t count = std::min<std::size_t>(64, end - position);
            const int channels = position >= monoFrom && position < monoTo ? 1 : 2;
            std::array<float *, 2> pointers{io[0].data() + position, io[1].data() + position};
            pad.process(pointers.data(), channels, static_cast<int>(count));
            position += count;
        }
        Buffer heardByChannel1 = input;
        std::fill(heardByChannel1[1].begin() + static_cast<std::ptrdiff_t>(monoFrom),
                  heardByChannel1[1].begin() + static_cast<std::ptrdiff_t>(monoTo), 0.0f);
        const Buffer expected = delayedBy(heardByChannel1, kDelay);
        CHECK(bitIdenticalIn({io[0]}, {delayedBy(input, kDelay)[0]}, 0, length));
        INFO("channel 1 is untouched while only channel 0 is processed");
        CHECK(bitIdenticalIn({io[1]}, {input[1]}, monoFrom, monoTo));
        INFO("channel 1 after the mono stretch");
        CHECK(bitIdenticalIn({io[1]}, {expected[1]}, monoTo, length));
        CHECK(bitIdenticalIn({io[1]}, {expected[1]}, 0, monoFrom));
    }
}

TEST_CASE("pad_change: a delay change is an equal-gain crossfade between the two taps",
          "[pad_change]") {
    const std::uint64_t seed = padSeed();
    INFO("seed " << seed);
    Rng rng(seed ^ 0xC4A6);
    const int fade30ms = static_cast<int>(samplesFor(kRate, 0.03));
    double worstLaw = 0.0;
    double worstClick = 0.0;
    for (const int maxDelay : {6, 3000}) {
        for (const int fade : {0, 1, 64, fade30ms, rng.uniformInt(2, 4000)}) {
            const std::pair<int, int> changes[] = {
                {0, maxDelay},
                {maxDelay, 0},
                {rng.uniformInt(0, maxDelay), rng.uniformInt(0, maxDelay)}};
            for (const auto &[from, to] : changes) {
                for (const bool program : {true, false}) {
                    const Buffer input =
                        program ? programSignal(kRate, 2, seed + 3) : sineSignal(rng, 2);
                    const std::size_t length = lengthOf(input);
                    const auto start = static_cast<std::size_t>(
                        rng.uniformInt(2000, static_cast<int>(length / 2)));
                    INFO("maxDelay " << maxDelay << ", fade " << fade << ", delay " << from
                                     << " -> " << to << ", change at " << start << ", "
                                     << (program ? "program" : "sine"));
                    LatencyPad pad;
                    prepareAt(pad, maxDelay, 512, 2, fade, from);
                    const PadRun run =
                        renderPad(pad, input, randomSchedule(length, 512, seed), {{start, to}});
                    const Buffer before = delayedBy(input, from);
                    const Buffer after = delayedBy(input, to);
                    const auto fadeEnd = start + static_cast<std::size_t>(fade);
                    CHECK(bitIdenticalIn(run.output, before, 0, start));
                    CHECK(bitIdenticalIn(run.output, after, fadeEnd, length));
                    const Buffer law =
                        crossfadeLaw(before, after, start, static_cast<std::size_t>(fade));
                    const double lawResidual = maxAbsDifferenceIn(run.output, law, start, fadeEnd);
                    const Excess click =
                        envelopeExcess(run.output, {&before, &after}, start, fadeEnd);
                    INFO("fade-law residual " << toDb(lawResidual) << " dBFS, click level "
                                              << toDb(click.peak) << " dBFS");
                    CHECK(lawResidual <= kNullTolerance);
                    CHECK(click.peak <= kNullTolerance);
                    CHECK(run.allocations == 0u);
                    worstLaw = std::max(worstLaw, lawResidual);
                    worstClick = std::max(worstClick, click.peak);
                }
            }
        }
    }
    std::cout << "[T07] pad_change: worst fade-law residual " << toDb(worstLaw)
              << " dBFS, worst click level " << toDb(worstClick) << " dBFS" << std::endl;
}

TEST_CASE("pad_change: a request during a fade waits for it, then fades on (latest wins)",
          "[pad_change]") {
    const std::uint64_t seed = padSeed();
    INFO("seed " << seed);
    Rng rng(seed ^ 0x3A1);
    constexpr int kMax = 40;
    constexpr int kFade = 200;
    const Buffer input = programSignal(kRate, 2, seed + 4);
    const std::size_t length = lengthOf(input);
    const auto start = static_cast<std::size_t>(rng.uniformInt(2000, 10000));
    const int d1 = rng.uniformInt(0, kMax);
    const int d2 = rng.uniformInt(0, kMax);
    const int ignored = rng.uniformInt(0, kMax);
    const int d3 = rng.uniformInt(0, kMax);
    INFO("start " << start << ", delays " << d1 << " -> " << d2 << " -> (" << ignored << ") -> "
                  << d3);
    LatencyPad pad;
    prepareAt(pad, kMax, 512, 2, kFade, d1);
    const PadRun run = renderPad(pad, input, randomSchedule(length, 512, seed),
                                 {{start, d2}, {start + 50, ignored}, {start + 80, d3}});
    const Buffer first = crossfadeLaw(delayedBy(input, d1), delayedBy(input, d2), start, kFade);
    const Buffer expected = crossfadeLaw(first, delayedBy(input, d3), start + kFade, kFade);
    CHECK(maxAbsDifferenceIn(run.output, expected, 0, length) <= kNullTolerance);
    CHECK(bitIdenticalIn(run.output, expected, 0, start));
    CHECK(bitIdenticalIn(run.output, expected, start + 2 * kFade, length));
    CHECK(pad.delay() == d3);
}

TEST_CASE("pad_change: a change is block-size invariant", "[pad_change]") {
    const std::uint64_t seed = padSeed();
    INFO("seed " << seed);
    Rng rng(seed ^ 0xB5);
    const Buffer input = programSignal(kRate, 2, seed + 5);
    const std::size_t length = lengthOf(input);
    const std::vector<DelayRequest> requests{
        {static_cast<std::size_t>(rng.uniformInt(100, 5000)), rng.uniformInt(0, 600)},
        {static_cast<std::size_t>(rng.uniformInt(5001, 9000)), rng.uniformInt(0, 600)},
        {static_cast<std::size_t>(rng.uniformInt(9001, 9500)), rng.uniformInt(0, 600)}};
    const auto renderWith = [&](const BlockSchedule &schedule) {
        LatencyPad pad;
        prepareAt(pad, 600, 512, 2, 1440, 17);
        return renderPad(pad, input, schedule, requests).output;
    };
    const Buffer reference = renderWith(fixedSchedule(length, 1));
    for (const int blockSize : {7, 64, 512, 1500}) {
        INFO("block size " << blockSize);
        const Buffer out = renderWith(fixedSchedule(length, blockSize));
        INFO(describeDifference(reference, out));
        CHECK(bitIdentical(reference, out));
    }
    const Buffer randomOut = renderWith(randomSchedule(length, 512, seed));
    INFO(describeDifference(reference, randomOut));
    CHECK(bitIdentical(reference, randomOut));
}

TEST_CASE("pad_change: reset() applies the requested delay at once and clears the history",
          "[pad_change]") {
    const std::uint64_t seed = padSeed();
    const Buffer input = programSignal(kRate, 2, seed + 6);
    const std::size_t length = lengthOf(input);
    const std::size_t half = length / 2;
    LatencyPad pad;
    prepareAt(pad, 64, 512, 2, 300, 3);
    renderPad(pad, tailFrom(input, 0), fixedSchedule(half, 64), {});
    pad.setDelay(41);
    pad.reset();
    const Buffer second = tailFrom(input, half);
    const PadRun run = renderPad(pad, second, fixedSchedule(lengthOf(second), 64), {});
    INFO(describeDifference(delayedBy(second, 41), run.output));
    CHECK(bitIdentical(delayedBy(second, 41), run.output));
}
