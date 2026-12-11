// Shared extra GainTrim (extras-catalog "Input / output trim", x_trim_in / x_trim_out).
//
// Thresholds and sources:
// - Gain accurate to ±0.01 dB, checked on every sample: extras-catalog "Required tests: Trims".
// - Range ±24 dB (clamped), 0 dB settled = bit-identical passthrough, a step ramps over the
//   smoothing time (settled by N + 1 samples, not before N / 2): the GainTrim job, 2026-11-23.
// - Click level ≤ -120 dBFS: envelope excess against the never-switched outputs
//   (SwitchHarness.h), the dsp-metrics null tolerance used as the repo's click rule.
// - Step bound 8 / N per sample: RampMetrics.h (chosen by dsp-tester).
// - Robustness (no NaN/inf, block-size invariance, determinism, reset = fresh, silence, extreme
//   input, no allocation in process): dsp-metrics "Correctness and robustness".
#include "common/AllocationCounter.h"
#include "common/DeviceHarness.h"
#include "components/extras/RampMetrics.h"
#include "components/extras/oversampling/SwitchHarness.h"
#include "dsp/GainTrim.h"

#include <catch2/catch_get_random_seed.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <limits>
#include <optional>
#include <vector>

using analog::shared::GainTrim;
using namespace analog_test;

namespace {

constexpr double kAccuracyDb = 0.01;
constexpr float kRangeDb = 24.0f;
const double kNullTolerance = dbToGain(-120.0);
constexpr int kMaxBlock = 512;
constexpr double kDefaultSmoothingMs = 20.0;
constexpr double kTrimRates[] = {44100.0, 48000.0, 96000.0, 192000.0};
constexpr float kInf = std::numeric_limits<float>::infinity();

std::uint64_t trimSeed() { return 0x7121ull ^ Catch::getSeed(); }

struct GainRequest {
    std::size_t at;
    float db;
};

struct TrimRun {
    Buffer output;
    std::size_t allocations = 0;
};

// Requests are applied before the block that starts at their position; every request position
// starts a block. Allocations inside setGainDb() and process() are counted.
TrimRun renderTrim(GainTrim &trim, const Buffer &input, const BlockSchedule &schedule,
                   std::vector<GainRequest> requests) {
    std::stable_sort(requests.begin(), requests.end(),
                     [](const GainRequest &a, const GainRequest &b) { return a.at < b.at; });
    std::vector<std::size_t> cuts;
    for (const GainRequest &request : requests)
        cuts.push_back(request.at);
    TrimRun run{input, 0};
    std::vector<float *> pointers(run.output.size());
    std::size_t position = 0;
    std::size_t next = 0;
    for (const int size : splitAt(schedule, cuts)) {
        for (std::size_t c = 0; c < run.output.size(); ++c)
            pointers[c] = run.output[c].data() + position;
        AllocationScope scope;
        while (next < requests.size() && requests[next].at == position)
            trim.setGainDb(requests[next++].db);
        trim.process(pointers.data(), static_cast<int>(run.output.size()), size);
        run.allocations += scope.count();
        position += static_cast<std::size_t>(size);
    }
    return run;
}

// Runs silence for three smoothing times plus a block, so any ramp has finished.
void settle(GainTrim &trim, int channels, double rate, double smoothingMs) {
    const std::size_t length =
        static_cast<std::size_t>(3.0 * smoothingSamples(rate, smoothingMs)) + kMaxBlock;
    const Buffer zeros(static_cast<std::size_t>(channels), Channel(length, 0.0f));
    renderTrim(trim, zeros, fixedSchedule(length, kMaxBlock), {});
}

void prepareTrim(GainTrim &trim, double rate, std::optional<double> smoothingMs) {
    if (smoothingMs)
        trim.prepare(rate, kMaxBlock, *smoothingMs);
    else
        trim.prepare(rate, kMaxBlock);
}

void prepareSettled(GainTrim &trim, double rate, int channels, float db,
                    double smoothingMs = kDefaultSmoothingMs) {
    trim.prepare(rate, kMaxBlock, smoothingMs);
    trim.setGainDb(db);
    settle(trim, channels, rate, smoothingMs);
}

struct GainError {
    double worstDb = 0.0;
    std::size_t channel = 0;
    std::size_t index = 0;
    bool signFlip = false;
};

// Worst |20 log10(y / x) - expected| over every sample with a normal, non-zero input.
GainError perSampleGainError(const Buffer &in, const Buffer &out, double expectedDb,
                             std::size_t from = 0) {
    GainError worst;
    for (std::size_t c = 0; c < in.size(); ++c)
        for (std::size_t i = from; i < in[c].size(); ++i) {
            const double x = in[c][i];
            if (std::abs(x) < 1.0e-20)
                continue;
            const double ratio = static_cast<double>(out[c][i]) / x;
            if (!(ratio > 0.0)) {
                worst = {INFINITY, c, i, true};
                return worst;
            }
            const double error = std::abs(gainToDb(ratio) - expectedDb);
            if (!(error <= worst.worstDb))
                worst = {error, c, i, false};
        }
    return worst;
}

Buffer sineInput(Rng &rng, double rate, int channels, double seconds = 0.2) {
    const double level = dbToGain(-18.0 + rng.uniform(-3.0, 3.0));
    const double frequency = 1000.0 * rng.uniform(0.97, 1.03);
    Buffer out;
    for (int c = 0; c < channels; ++c)
        out.push_back(sine(rate, samplesFor(rate, seconds), frequency, level, 0.9 * c));
    return out;
}

Buffer replicateChannel(const Channel &channel, int channels) {
    return Buffer(static_cast<std::size_t>(channels), channel);
}

// Random automation every `spacing` samples within ±limitDb.
std::vector<GainRequest> randomAutomation(Rng &rng, std::size_t length, std::size_t spacing,
                                          double limitDb) {
    std::vector<GainRequest> requests;
    for (std::size_t at = spacing / 2; at < length; at += spacing)
        requests.push_back({at, static_cast<float>(rng.uniform(-limitDb, limitDb))});
    return requests;
}

bool withinDb(double gain, double targetGain) {
    return gain > 0.0 && targetGain > 0.0 &&
           std::abs(gainToDb(gain) - gainToDb(targetGain)) <= kAccuracyDb;
}

} // namespace

TEST_CASE("gain_trim_accuracy: settled gain within ±0.01 dB on every sample, every rate",
          "[gain_trim_accuracy]") {
    const std::uint64_t seed = trimSeed();
    INFO("seed " << seed);
    Rng rng(seed);
    std::vector<float> gains{-24.0f, -18.0f, -12.0f, -6.0f, -3.0f, -1.0f, -0.5f, -0.1f, -0.01f,
                             0.01f,  0.1f,   0.5f,   1.0f,  3.0f,  6.0f,  12.0f, 18.0f, 24.0f};
    for (int k = 0; k < 4; ++k)
        gains.push_back(static_cast<float>(rng.uniform(-24.0, 24.0)));
    double worstDb = 0.0;
    double worstReportedDb = 0.0;
    for (const double rate : kTrimRates) {
        const Buffer program = programSignal(rate, 2, seed + 1);
        const Buffer tone = sineInput(rng, rate, 2);
        for (const float db : gains) {
            for (const Buffer *input : {&program, &tone}) {
                INFO("rate " << rate << ", gain " << db << " dB, "
                             << (input == &program ? "program" : "sine"));
                GainTrim trim;
                prepareSettled(trim, rate, 2, db);
                const TrimRun run = renderTrim(trim, *input,
                                               randomSchedule(lengthOf(*input), kMaxBlock, seed), {});
                const GainError error = perSampleGainError(*input, run.output, db);
                INFO("worst per-sample error " << error.worstDb << " dB at channel "
                                               << error.channel << ", sample " << error.index
                                               << (error.signFlip ? " (sign flipped)" : ""));
                CHECK(error.worstDb <= kAccuracyDb);
                const double reported = std::abs(static_cast<double>(trim.currentGainDb()) - db);
                INFO("currentGainDb() " << trim.currentGainDb());
                CHECK(reported <= kAccuracyDb);
                CHECK(run.allocations == 0u);
                worstDb = std::max(worstDb, error.worstDb);
                worstReportedDb = std::max(worstReportedDb, reported);
            }
        }
    }
    std::cout << "[gain_trim_accuracy] worst per-sample gain error " << worstDb
              << " dB, worst currentGainDb() error " << worstReportedDb << " dB (pass ±"
              << kAccuracyDb << " dB)" << std::endl;
}

TEST_CASE("gain_trim_passthrough: 0 dB settled is bit-identical to the input",
          "[gain_trim_passthrough]") {
    const std::uint64_t seed = trimSeed();
    INFO("seed " << seed);
    Rng rng(seed ^ 0x0DB);

    SECTION("set to 0 dB and settled, any block schedule and channel count") {
        for (const double rate : kTrimRates) {
            for (const int channels : {1, 2, 8}) {
                INFO("rate " << rate << ", channels " << channels);
                const Buffer input = programSignal(rate, channels, seed + 2);
                const std::size_t length = lengthOf(input);
                for (const BlockSchedule &schedule :
                     {fixedSchedule(length, 1), fixedSchedule(length, 7),
                      fixedSchedule(length, kMaxBlock), randomSchedule(length, kMaxBlock, seed)}) {
                    GainTrim trim;
                    prepareSettled(trim, rate, channels, 0.0f);
                    const TrimRun run = renderTrim(trim, input, schedule, {});
                    INFO(describeDifference(input, run.output));
                    CHECK(bitIdentical(input, run.output));
                    CHECK(run.allocations == 0u);
                }
            }
        }
    }

    SECTION("back to 0 dB after a ramp: bit-identical once the smoothing time has passed") {
        for (const double rate : kTrimRates) {
            for (const float from :
                 {6.0f, -24.0f, 24.0f, -0.01f, static_cast<float>(rng.uniform(-24.0, 24.0))}) {
                const Buffer input = programSignal(rate, 2, seed + 3);
                const std::size_t length = lengthOf(input);
                const auto start = static_cast<std::size_t>(rng.uniformInt(500, 5000));
                const auto settledFrom =
                    start + static_cast<std::size_t>(settleDeadline(rate, kDefaultSmoothingMs));
                INFO("rate " << rate << ", " << from << " dB -> 0 dB at sample " << start
                             << ", checked from " << settledFrom);
                GainTrim trim;
                prepareSettled(trim, rate, 2, from);
                const TrimRun run = renderTrim(trim, input, randomSchedule(length, kMaxBlock, seed),
                                               {{start, 0.0f}});
                CHECK(bitIdenticalIn(run.output, input, settledFrom, length));
                INFO("worst difference after settling "
                     << toDb(maxAbsDifferenceIn(run.output, input, settledFrom, length))
                     << " dBFS");
                CHECK(maxAbsDifferenceIn(run.output, input, settledFrom, length) == 0.0);
            }
        }
    }

    SECTION("subnormal and signed-zero input pass through unchanged at 0 dB") {
        Channel tiny = concat({subnormals(rng, 4096), Channel(64, -0.0f), Channel(64, 0.0f)});
        const Buffer input = replicateChannel(tiny, 2);
        GainTrim trim;
        prepareSettled(trim, 48000.0, 2, 0.0f);
        const TrimRun run = renderTrim(trim, input, fixedSchedule(lengthOf(input), 64), {});
        INFO(describeDifference(input, run.output));
        CHECK(bitIdentical(input, run.output));
    }
}

TEST_CASE("gain_trim_clamp: requests outside ±24 dB clamp to the range edge",
          "[gain_trim_clamp]") {
    const std::uint64_t seed = trimSeed();
    INFO("seed " << seed);
    Rng rng(seed ^ 0xC1A);
    const float above[] = {24.0f, 24.001f, 24.5f, 30.0f, 1000.0f, 1.0e30f};
    const float inside[] = {23.99f, -23.99f};
    for (const double rate : {44100.0, 48000.0, 192000.0}) {
        const Buffer input = sineInput(rng, rate, 2);
        const auto check = [&](float requested, double expected) {
            INFO("rate " << rate << ", requested " << requested << " dB, expected " << expected
                         << " dB");
            GainTrim trim;
            prepareSettled(trim, rate, 2, requested);
            const TrimRun run =
                renderTrim(trim, input, fixedSchedule(lengthOf(input), kMaxBlock), {});
            CHECK(allFinite(run.output));
            const GainError error = perSampleGainError(input, run.output, expected);
            INFO("worst per-sample error " << error.worstDb << " dB, currentGainDb() "
                                           << trim.currentGainDb());
            CHECK(error.worstDb <= kAccuracyDb);
            CHECK(std::abs(static_cast<double>(trim.currentGainDb()) - expected) <= kAccuracyDb);
        };
        for (const float value : above) {
            check(value, kRangeDb);
            check(-value, -kRangeDb);
        }
        for (const float value : inside)
            check(value, value);
    }
    // Spec gap: the job does not say whether ±inf dB clamps to the edge or is ignored.
    for (const float value : {kInf, -kInf}) {
        GainTrim trim;
        prepareSettled(trim, 48000.0, 2, value);
        std::cout << "[gain_trim_clamp] setGainDb(" << value << "): currentGainDb() "
                  << trim.currentGainDb() << " (report only)" << std::endl;
    }
}

TEST_CASE("gain_trim_smoothing: a step ramps over the smoothing time, no zipper, no click",
          "[gain_trim_smoothing]") {
    const std::uint64_t seed = trimSeed();
    INFO("seed " << seed);
    Rng rng(seed ^ 0x5300);
    constexpr double kDcLevel = 0.25;
    double worstStep = 0.0;
    double worstClick = 0.0;
    long long worstSettleOverN = 0;
    const std::vector<std::optional<double>> smoothings{std::nullopt, 5.0, 50.0,
                                                        rng.uniform(2.0, 100.0)};
    for (const double rate : kTrimRates) {
        for (const std::optional<double> &smoothing : smoothings) {
            const double ms = smoothing.value_or(kDefaultSmoothingMs);
            const double n = smoothingSamples(rate, ms);
            const float randomA = static_cast<float>(rng.uniform(-24.0, 24.0));
            const float randomB = static_cast<float>(rng.uniform(-24.0, 24.0));
            const std::pair<float, float> steps[] = {
                {0.0f, 24.0f}, {0.0f, -24.0f}, {-24.0f, 24.0f}, {24.0f, -24.0f},
                {6.0f, 6.5f},  {randomA, randomB}};
            for (const auto &[from, to] : steps) {
                const auto start = static_cast<std::size_t>(rng.uniformInt(600, 3000));
                const std::size_t length = start + static_cast<std::size_t>(3.0 * n) + 1000;
                Buffer input{Channel(length, static_cast<float>(kDcLevel)),
                             sine(rate, length, 997.0 * rng.uniform(0.98, 1.02), 0.5)};
                INFO("rate " << rate << ", smoothing " << ms << " ms"
                             << (smoothing ? "" : " (default argument)") << ", " << from
                             << " dB -> " << to << " dB at sample " << start);
                const auto renderSteady = [&](float db) {
                    GainTrim steady;
                    prepareTrim(steady, rate, smoothing);
                    steady.setGainDb(db);
                    settle(steady, 2, rate, ms);
                    return renderTrim(steady, input, fixedSchedule(length, kMaxBlock), {}).output;
                };
                const Buffer steadyFrom = renderSteady(from);
                const Buffer steadyTo = renderSteady(to);

                GainTrim trim;
                prepareTrim(trim, rate, smoothing);
                trim.setGainDb(from);
                settle(trim, 2, rate, ms);
                const TrimRun run = renderTrim(trim, input, randomSchedule(length, kMaxBlock, seed),
                                               {{start, to}});
                CHECK(run.allocations == 0u);

                std::vector<double> gain(length);
                for (std::size_t i = 0; i < length; ++i)
                    gain[i] = static_cast<double>(run.output[0][i]) / kDcLevel;
                const double gainFrom = static_cast<double>(steadyFrom[0][0]) / kDcLevel;
                const double gainTo = static_cast<double>(steadyTo[0][0]) / kDcLevel;
                const RampShape shape =
                    analyzeRamp(gain, start, gainFrom, gainTo, rate, ms, withinDb);
                const Excess click = envelopeExcess(run.output, {&steadyFrom, &steadyTo}, 0, length);
                INFO("settles after " << shape.settleSamples << " samples (N = " << n
                                      << ", deadline " << settleDeadline(rate, ms)
                                      << "), settled at N/2: " << shape.settledAtHalf
                                      << ", largest step " << shape.largestStepFraction * n
                                      << " / N of the step, overshoot " << shape.overshoot
                                      << ", click level " << toDb(click.peak) << " dBFS at sample "
                                      << click.index);
                CHECK(shape.settledBeforeStep);
                CHECK(shape.settleSamples >= 0);
                CHECK(shape.settleSamples <= settleDeadline(rate, ms));
                if (std::abs(to - from) >= 1.0f)
                    CHECK_FALSE(shape.settledAtHalf);
                CHECK(shape.largestStepFraction <= kStepBoundTimesN / n);
                CHECK(click.peak <= kNullTolerance);
                const auto settled = start + static_cast<std::size_t>(settleDeadline(rate, ms));
                INFO("after the ramp the output must equal the never-switched output");
                CHECK(bitIdenticalIn(run.output, steadyTo, settled, length));
                CHECK(std::abs(static_cast<double>(trim.currentGainDb()) - to) <= kAccuracyDb);

                worstStep = std::max(worstStep, shape.largestStepFraction * n);
                worstClick = std::max(worstClick, click.peak);
                worstSettleOverN =
                    std::max(worstSettleOverN,
                             shape.settleSamples - static_cast<long long>(std::ceil(n)));
            }
        }
    }
    std::cout << "[gain_trim_smoothing] worst largest step " << worstStep << " / N (bound "
              << kStepBoundTimesN << " / N), worst click level " << toDb(worstClick)
              << " dBFS (pass -120), worst settle - ceil(N) " << worstSettleOverN
              << " samples (pass <= 1)" << std::endl;
}

TEST_CASE("gain_trim_smoothing: a new target during a ramp glides on without a click",
          "[gain_trim_smoothing]") {
    const std::uint64_t seed = trimSeed();
    INFO("seed " << seed);
    Rng rng(seed ^ 0x7E7);
    for (const double rate : kTrimRates) {
        const double n = smoothingSamples(rate, kDefaultSmoothingMs);
        const float a = static_cast<float>(rng.uniform(-24.0, 24.0));
        const float b = static_cast<float>(rng.uniform(-24.0, 24.0));
        const float c = static_cast<float>(rng.uniform(-24.0, 24.0));
        const auto first = static_cast<std::size_t>(rng.uniformInt(600, 3000));
        const std::size_t second = first + static_cast<std::size_t>(n / 3.0);
        const std::size_t length = second + static_cast<std::size_t>(3.0 * n) + 1000;
        const Buffer input = programSignal(rate, 2, seed + 4);
        Buffer io{Channel(length, 0.0f), Channel(length, 0.0f)};
        for (std::size_t ch = 0; ch < 2; ++ch)
            std::copy_n(input[ch].begin(), std::min(length, input[ch].size()), io[ch].begin());
        INFO("rate " << rate << ", " << a << " -> " << b << " dB at " << first << ", -> " << c
                     << " dB at " << second);
        const auto renderSteady = [&](float db) {
            GainTrim steady;
            prepareSettled(steady, rate, 2, db);
            return renderTrim(steady, io, fixedSchedule(length, kMaxBlock), {}).output;
        };
        const Buffer steadyA = renderSteady(a);
        const Buffer steadyB = renderSteady(b);
        const Buffer steadyC = renderSteady(c);
        GainTrim trim;
        prepareSettled(trim, rate, 2, a);
        const TrimRun run = renderTrim(trim, io, randomSchedule(length, kMaxBlock, seed),
                                       {{first, b}, {second, c}});
        const Excess click = envelopeExcess(run.output, {&steadyA, &steadyB, &steadyC}, 0, length);
        INFO("click level " << toDb(click.peak) << " dBFS at sample " << click.index);
        CHECK(click.peak <= kNullTolerance);
        const auto settled = second + static_cast<std::size_t>(settleDeadline(rate, kDefaultSmoothingMs));
        CHECK(bitIdenticalIn(run.output, steadyC, settled, length));
        CHECK(run.allocations == 0u);
    }
}

TEST_CASE("gain_trim_robustness: dsp-metrics correctness checks under automation",
          "[gain_trim_robustness]") {
    const std::uint64_t seed = trimSeed();
    INFO("seed " << seed);
    Rng rng(seed ^ 0xB0B);
    constexpr double kRate = 48000.0;

    SECTION("no allocation in process, setGainDb or reset") {
        const Buffer input = programSignal(kRate, 2, seed + 5);
        const std::size_t length = lengthOf(input);
        GainTrim trim;
        trim.prepare(kRate, kMaxBlock);
        const TrimRun run = renderTrim(trim, input, randomSchedule(length, kMaxBlock, seed),
                                       randomAutomation(rng, length, 97, 30.0));
        CHECK(run.allocations == 0u);
        AllocationScope scope;
        trim.reset();
        trim.setGainDb(3.0f);
        CHECK(scope.count() == 0u);
    }

    SECTION("block-size invariance under automation") {
        for (const double rate : kSampleRates) {
            INFO("rate " << rate);
            const Buffer input = programSignal(rate, 2, seed + 6);
            const std::size_t length = lengthOf(input);
            const std::vector<GainRequest> automation = randomAutomation(rng, length, 331, 30.0);
            const auto renderWith = [&](const BlockSchedule &schedule) {
                GainTrim trim;
                trim.prepare(rate, kMaxBlock);
                return renderTrim(trim, input, schedule, automation).output;
            };
            const Buffer reference = renderWith(fixedSchedule(length, 1));
            for (const int blockSize : {7, 64, kMaxBlock}) {
                INFO("block size " << blockSize);
                const Buffer out = renderWith(fixedSchedule(length, blockSize));
                INFO(describeDifference(reference, out));
                CHECK(bitIdentical(reference, out));
            }
            const Buffer randomOut = renderWith(randomSchedule(length, kMaxBlock, seed));
            INFO("random schedule: " << describeDifference(reference, randomOut));
            CHECK(bitIdentical(reference, randomOut));
        }
    }

    SECTION("determinism: two runs are bit-identical") {
        const Buffer input = programSignal(kRate, 2, seed + 7);
        const std::size_t length = lengthOf(input);
        const std::vector<GainRequest> automation = randomAutomation(rng, length, 211, 30.0);
        const BlockSchedule schedule = randomSchedule(length, kMaxBlock, seed);
        GainTrim first;
        GainTrim second;
        first.prepare(kRate, kMaxBlock);
        second.prepare(kRate, kMaxBlock);
        const Buffer a = renderTrim(first, input, schedule, automation).output;
        const Buffer b = renderTrim(second, input, schedule, automation).output;
        INFO(describeDifference(a, b));
        CHECK(bitIdentical(a, b));
    }

    SECTION("reset() then the same input equals a fresh instance") {
        const Buffer dirty = programSignal(kRate, 2, seed + 8);
        const Buffer input = programSignal(kRate, 2, seed + 9);
        const std::size_t length = lengthOf(input);
        for (const float db : {0.0f, -24.0f, 24.0f, static_cast<float>(rng.uniform(-24.0, 24.0))}) {
            INFO("gain " << db << " dB");
            GainTrim fresh;
            fresh.prepare(kRate, kMaxBlock);
            fresh.setGainDb(db);
            fresh.reset();
            const Buffer expected =
                renderTrim(fresh, input, fixedSchedule(length, 64), {}).output;

            GainTrim used;
            used.prepare(kRate, kMaxBlock);
            const std::size_t dirtyLength = lengthOf(dirty);
            std::vector<GainRequest> automation = randomAutomation(rng, dirtyLength, 157, 30.0);
            automation.push_back({dirtyLength - 10, -db});
            renderTrim(used, dirty, randomSchedule(dirtyLength, kMaxBlock, seed), automation);
            used.setGainDb(db);
            used.reset();
            const Buffer afterReset = renderTrim(used, input, fixedSchedule(length, 64), {}).output;
            INFO(describeDifference(expected, afterReset));
            CHECK(bitIdentical(expected, afterReset));
        }
    }

    SECTION("every channel follows the same gain trajectory (8 channels vs 8 mono runs)") {
        const Buffer input = programSignal(kRate, 8, seed + 10);
        const std::size_t length = lengthOf(input);
        const std::vector<GainRequest> automation = randomAutomation(rng, length, 401, 30.0);
        const BlockSchedule schedule = randomSchedule(length, kMaxBlock, seed);
        GainTrim multi;
        multi.prepare(kRate, kMaxBlock);
        const Buffer together = renderTrim(multi, input, schedule, automation).output;
        for (std::size_t c = 0; c < input.size(); ++c) {
            INFO("channel " << c);
            GainTrim mono;
            mono.prepare(kRate, kMaxBlock);
            const Buffer alone = renderTrim(mono, {input[c]}, schedule, automation).output;
            CHECK(bitIdentical(alone, {together[c]}));
        }
    }

    SECTION("silence in, silence out, under any automation") {
        const std::size_t length = samplesFor(kRate, 0.5);
        const Buffer zeros(2, Channel(length, 0.0f));
        GainTrim trim;
        trim.prepare(kRate, kMaxBlock);
        const TrimRun run = renderTrim(trim, zeros, randomSchedule(length, kMaxBlock, seed),
                                       randomAutomation(rng, length, 53, 40.0));
        CHECK(maxAbs(run.output) == 0.0);
    }

    SECTION("extreme automation and extreme input: finite, within +24 dB, recovers") {
        const std::size_t length = samplesFor(kRate, 0.25);
        const float extremes[] = {kInf, -kInf, 1.0e30f, -1.0e30f, 1000.0f, -1000.0f,
                                  24.0f, -24.0f, 0.0f};
        std::vector<GainRequest> automation;
        for (std::size_t i = 0; i < length; i += static_cast<std::size_t>(rng.uniformInt(1, 3))) {
            const bool pickExtreme = rng.uniform() < 0.5;
            const float db = pickExtreme ? extremes[rng.uniformInt(0, 8)]
                                         : static_cast<float>(rng.uniform(-60.0, 60.0));
            automation.push_back({i, db});
        }
        const std::vector<std::pair<const char *, Buffer>> inputs{
            {"+12 dBFS sine", replicateChannel(sine(kRate, length, 1000.0, dbToGain(12.0)), 2)},
            {"full-scale square", replicateChannel(square(kRate, length, 100.0, 1.0), 2)},
            {"impulses", replicateChannel(impulses(length, 101, 1.0), 2)},
            {"program", programSignal(kRate, 2, seed + 11)}};
        const double maxGain = dbToGain(kRangeDb) * (1.0 + 1.0e-6);
        for (const auto &[name, input] : inputs) {
            for (const bool singleSample : {true, false}) {
                INFO(name << ", " << (singleSample ? "block size 1" : "random blocks"));
                const std::size_t inputLength = lengthOf(input);
                GainTrim trim;
                trim.prepare(kRate, kMaxBlock);
                const TrimRun run = renderTrim(
                    trim, input,
                    singleSample ? fixedSchedule(inputLength, 1)
                                 : randomSchedule(inputLength, kMaxBlock, seed),
                    automation);
                CHECK(allFinite(run.output));
                CHECK(std::isfinite(trim.currentGainDb()));
                double worstRatio = 0.0;
                for (std::size_t c = 0; c < input.size(); ++c)
                    for (std::size_t i = 0; i < inputLength; ++i)
                        if (input[c][i] != 0.0f)
                            worstRatio = std::max(worstRatio,
                                                  std::abs(static_cast<double>(run.output[c][i]) /
                                                           static_cast<double>(input[c][i])));
                INFO("largest |y / x| " << worstRatio << " (limit " << maxGain << ")");
                CHECK(worstRatio <= maxGain);
                CHECK(run.allocations == 0u);

                trim.setGainDb(0.0f);
                settle(trim, 2, kRate, kDefaultSmoothingMs);
                const Buffer probe = programSignal(kRate, 2, seed + 12);
                const Buffer recovered =
                    renderTrim(trim, probe, fixedSchedule(lengthOf(probe), 64), {}).output;
                INFO("recovery at 0 dB: " << describeDifference(probe, recovered));
                CHECK(bitIdentical(probe, recovered));
            }
        }
    }

    SECTION("NaN gain request (report only: the job does not define it)") {
        const Buffer input = programSignal(kRate, 2, seed + 13);
        GainTrim trim;
        trim.prepare(kRate, kMaxBlock);
        const TrimRun run = renderTrim(trim, input, fixedSchedule(lengthOf(input), 64),
                                       {{100, std::numeric_limits<float>::quiet_NaN()}});
        std::cout << "[gain_trim_robustness] setGainDb(NaN): output "
                  << (allFinite(run.output) ? "finite" : "NOT finite") << ", currentGainDb() "
                  << trim.currentGainDb() << " (report only)" << std::endl;
    }
}
