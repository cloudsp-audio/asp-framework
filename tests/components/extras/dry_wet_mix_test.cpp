// Shared extra DryWetMix (extras-catalog "Mix", x_mix 0-100%, result written into the wet buffer).
//
// Thresholds and sources:
// - 0% bit-identical to the latency-delayed dry, 100% bit-identical to the wet, 50% of a
//   pure-delay device gives no comb filtering: extras-catalog "Required tests: Mix".
// - No comb: magnitude response 20 Hz-20 kHz within ±0.5 dB (dsp-metrics frequency-response pass;
//   ±0.2 dB target reported) and the output nulls the delayed input to ≤ -120 dBFS (dsp-metrics
//   null tolerance). The dry is aligned with LatencyPad, as the plugin does.
// - Linear-gain crossfade: extras-catalog "Mix" design; residual against (1 - m) dry + m wet
//   ≤ -120 dBFS.
// - Smoothing: settled by N + 1 samples, not before N / 2, within 0.00115 (the gain step of
//   0.01 dB, the trims' accuracy, applied to a full-scale wet); click level ≤ -120 dBFS; step
//   bound 8 / N (RampMetrics.h, chosen by dsp-tester).
// - Robustness: dsp-metrics "Correctness and robustness".
#include "common/AllocationCounter.h"
#include "common/DeviceHarness.h"
#include "common/SpectrumAnalysis.h"
#include "common/TestDevices.h"
#include "components/extras/RampMetrics.h"
#include "components/extras/oversampling/SwitchHarness.h"
#include "dsp/DryWetMix.h"
#include "dsp/LatencyPad.h"

#include <catch2/catch_get_random_seed.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <limits>
#include <optional>
#include <tuple>
#include <utility>
#include <vector>

using analog::shared::DryWetMix;
using analog::shared::LatencyPad;
using namespace analog_test;

namespace {

const double kNullTolerance = dbToGain(-120.0);
const double kMixTolerance = dbToGain(0.01) - 1.0;
constexpr double kResponsePassDb = 0.5;
constexpr double kResponseTargetDb = 0.2;
constexpr int kMaxBlock = 512;
constexpr int kMixChannels = 8;
constexpr int kMaxPadDelay = 4096;
constexpr double kDefaultSmoothingMs = 20.0;
constexpr double kMixRates[] = {44100.0, 48000.0, 96000.0, 192000.0};
constexpr float kInf = std::numeric_limits<float>::infinity();

std::uint64_t mixSeed() { return 0xD3A7ull ^ Catch::getSeed(); }

struct MixRequest {
    std::size_t at;
    float mix;
};

struct MixRun {
    Buffer output;
    std::size_t allocations = 0;
};

// Requests are applied before the block that starts at their position. Allocations inside
// setMix() and process() are counted.
MixRun renderMix(DryWetMix &mixer, const Buffer &dry, const Buffer &wet,
                 const BlockSchedule &schedule, std::vector<MixRequest> requests) {
    std::stable_sort(requests.begin(), requests.end(),
                     [](const MixRequest &a, const MixRequest &b) { return a.at < b.at; });
    std::vector<std::size_t> cuts;
    for (const MixRequest &request : requests)
        cuts.push_back(request.at);
    MixRun run{wet, 0};
    std::vector<const float *> dryPointers(dry.size());
    std::vector<float *> wetPointers(run.output.size());
    std::size_t position = 0;
    std::size_t next = 0;
    for (const int size : splitAt(schedule, cuts)) {
        for (std::size_t c = 0; c < run.output.size(); ++c) {
            dryPointers[c] = dry[c].data() + position;
            wetPointers[c] = run.output[c].data() + position;
        }
        AllocationScope scope;
        while (next < requests.size() && requests[next].at == position)
            mixer.setMix(requests[next++].mix);
        mixer.process(dryPointers.data(), wetPointers.data(), static_cast<int>(run.output.size()),
                      size);
        run.allocations += scope.count();
        position += static_cast<std::size_t>(size);
    }
    return run;
}

void settle(DryWetMix &mixer, int channels, double rate, double smoothingMs) {
    const std::size_t length =
        static_cast<std::size_t>(3.0 * smoothingSamples(rate, smoothingMs)) + kMaxBlock;
    const Buffer zeros(static_cast<std::size_t>(channels), Channel(length, 0.0f));
    renderMix(mixer, zeros, zeros, fixedSchedule(length, kMaxBlock), {});
}

void prepareMix(DryWetMix &mixer, double rate, std::optional<double> smoothingMs) {
    if (smoothingMs)
        mixer.prepare(rate, kMaxBlock, kMixChannels, *smoothingMs);
    else
        mixer.prepare(rate, kMaxBlock, kMixChannels);
}

void prepareSettled(DryWetMix &mixer, double rate, int channels, float mix,
                    double smoothingMs = kDefaultSmoothingMs) {
    mixer.prepare(rate, kMaxBlock, kMixChannels, smoothingMs);
    mixer.setMix(mix);
    settle(mixer, channels, rate, smoothingMs);
}

// The device under the mix: a pure delay, as the plugin's wet path would report it.
Buffer throughPureDelay(const Buffer &input, int delay, double rate) {
    PureDelayDevice device(delay);
    device.prepare(rate, kMaxBlock, static_cast<int>(input.size()));
    Buffer io = input;
    std::vector<float *> pointers(io.size());
    for (std::size_t position = 0; position < lengthOf(io); position += kMaxBlock) {
        const auto count = static_cast<int>(std::min<std::size_t>(kMaxBlock, lengthOf(io) - position));
        for (std::size_t c = 0; c < io.size(); ++c)
            pointers[c] = io[c].data() + position;
        device.process(pointers.data(), static_cast<int>(io.size()), count);
    }
    return io;
}

// The dry path as the plugin builds it: the input through a LatencyPad set to the wet latency.
Buffer throughPad(const Buffer &input, int delay) {
    LatencyPad pad;
    pad.prepare(kMaxPadDelay, kMaxBlock, static_cast<int>(input.size()), 960);
    pad.setDelay(delay);
    pad.reset();
    Buffer io = input;
    std::vector<float *> pointers(io.size());
    for (std::size_t position = 0; position < lengthOf(io); position += kMaxBlock) {
        const auto count = static_cast<int>(std::min<std::size_t>(kMaxBlock, lengthOf(io) - position));
        for (std::size_t c = 0; c < io.size(); ++c)
            pointers[c] = io[c].data() + position;
        pad.process(pointers.data(), static_cast<int>(io.size()), count);
    }
    return io;
}

Buffer cubic(Buffer buffer) {
    for (Channel &channel : buffer)
        for (float &sample : channel)
            sample = CubicNonlinearDevice::apply(sample);
    return buffer;
}

Buffer delayedBy(const Buffer &input, int delay) {
    Buffer out;
    for (const Channel &channel : input)
        out.push_back(delayed(channel, static_cast<std::size_t>(delay)));
    for (Channel &channel : out)
        channel.resize(lengthOf(input));
    return out;
}

// Two program signals cut to a common length (each seed picks its own start offset).
std::pair<Buffer, Buffer> programPair(double rate, int channels, std::uint64_t seedA,
                                      std::uint64_t seedB) {
    Buffer a = programSignal(rate, channels, seedA);
    Buffer b = programSignal(rate, channels, seedB);
    const std::size_t length = std::min(lengthOf(a), lengthOf(b));
    for (Buffer *buffer : {&a, &b})
        for (Channel &channel : *buffer)
            channel.resize(length);
    return {std::move(a), std::move(b)};
}

Buffer replicateChannel(const Channel &channel, int channels) {
    return Buffer(static_cast<std::size_t>(channels), channel);
}

std::vector<MixRequest> randomAutomation(Rng &rng, std::size_t length, std::size_t spacing) {
    std::vector<MixRequest> requests;
    for (std::size_t at = spacing / 2; at < length; at += spacing)
        requests.push_back({at, static_cast<float>(rng.uniform())});
    return requests;
}

// Worst |out - ((1 - m) dry + m wet)|, the law computed in double.
double lawResidual(const Buffer &dry, const Buffer &wet, const Buffer &out, float mix) {
    const double m = mix;
    double worst = 0.0;
    for (std::size_t c = 0; c < out.size(); ++c)
        for (std::size_t i = 0; i < out[c].size(); ++i) {
            const double expected = (1.0 - m) * dry[c][i] + m * wet[c][i];
            worst = std::max(worst, std::abs(static_cast<double>(out[c][i]) - expected));
        }
    return worst;
}

// Worst distance outside [min(dry, wet), max(dry, wet)] per sample, relative to max(1, |dry|,
// |wet|) so float rounding at +12 dBFS is not counted as a click.
double crossfadeEnvelopeExcess(const Buffer &dry, const Buffer &wet, const Buffer &out) {
    double worst = 0.0;
    for (std::size_t c = 0; c < out.size(); ++c)
        for (std::size_t i = 0; i < out[c].size(); ++i) {
            const double d = dry[c][i];
            const double w = wet[c][i];
            const double y = out[c][i];
            const double scale = std::max({1.0, std::abs(d), std::abs(w)});
            const double excess = std::max({0.0, std::min(d, w) - y, y - std::max(d, w)}) / scale;
            if (!(excess <= worst))
                worst = excess;
        }
    return worst;
}

struct CombResult {
    double worstDb = 0.0;
    double atHz = 0.0;
};

// Magnitude of out's impulse response at 1/12-octave points from 20 Hz to min(20 kHz, 0.45 fs).
CombResult responseDeviation(const Channel &impulseResponse, std::size_t origin, double rate) {
    std::vector<double> h(impulseResponse.begin(), impulseResponse.end());
    std::vector<double> fractions;
    const double top = std::min(20000.0, 0.45 * rate);
    for (double f = 20.0; f <= top * 1.0001; f *= std::pow(2.0, 1.0 / 12.0))
        fractions.push_back(f / rate);
    fractions.push_back(top / rate);
    CombResult result;
    for (const ResponsePoint &point : responseFromImpulse(h, origin, fractions)) {
        const double deviation = std::abs(point.magnitudeDb);
        if (!(deviation <= result.worstDb))
            result = {deviation, point.fraction * rate};
    }
    return result;
}

} // namespace

TEST_CASE("dry_wet_mix_endpoints: 0% = latency-delayed dry, 100% = wet, bit-identical",
          "[dry_wet_mix_endpoints]") {
    const std::uint64_t seed = mixSeed();
    INFO("seed " << seed);
    Rng rng(seed);
    for (const double rate : kMixRates) {
        for (const int delay : {0, 1, rng.uniformInt(2, 3000)}) {
            for (const int channels : {1, 2, kMixChannels}) {
                const Buffer input = programSignal(rate, channels, seed + 1);
                const std::size_t length = lengthOf(input);
                const Buffer wet = cubic(throughPureDelay(input, delay, rate));
                const Buffer dry = throughPad(input, delay);
                INFO("rate " << rate << ", device latency " << delay << ", channels "
                             << channels);
                REQUIRE(bitIdentical(dry, delayedBy(input, delay)));
                const BlockSchedule schedule = randomSchedule(length, kMaxBlock, seed);

                for (const auto &[mix, expected, name] :
                     {std::tuple{0.0f, &dry, "0% vs dry"}, std::tuple{1.0f, &wet, "100% vs wet"}}) {
                    INFO(name << ", settled");
                    DryWetMix mixer;
                    prepareSettled(mixer, rate, channels, mix);
                    const MixRun run = renderMix(mixer, dry, wet, schedule, {});
                    INFO(describeDifference(*expected, run.output));
                    CHECK(bitIdentical(*expected, run.output));
                    CHECK(run.allocations == 0u);
                }

                for (const auto &[mix, expected, name] :
                     {std::tuple{0.0f, &dry, "50% -> 0%, after the ramp"},
                      std::tuple{1.0f, &wet, "50% -> 100%, after the ramp"}}) {
                    const auto start = static_cast<std::size_t>(rng.uniformInt(500, 5000));
                    const auto settled =
                        start + static_cast<std::size_t>(settleDeadline(rate, kDefaultSmoothingMs));
                    INFO(name << ", step at " << start << ", checked from " << settled);
                    DryWetMix mixer;
                    prepareSettled(mixer, rate, channels, 0.5f);
                    const MixRun run = renderMix(mixer, dry, wet, schedule, {{start, mix}});
                    CHECK(bitIdenticalIn(run.output, *expected, settled, length));
                    CHECK(run.allocations == 0u);
                }
            }
        }
    }
}

TEST_CASE("dry_wet_mix_no_comb: 50% of a pure-delay device aligned by LatencyPad is flat",
          "[dry_wet_mix_no_comb]") {
    const std::uint64_t seed = mixSeed();
    INFO("seed " << seed);
    Rng rng(seed ^ 0xC0B);
    double worstDb = 0.0;
    double worstNull = 0.0;
    double weakestControlDb = INFINITY;
    for (const double rate : kMixRates) {
        for (const int delay : {0, 1, 7, 64, rng.uniformInt(65, 4000)}) {
            INFO("rate " << rate << ", device latency " << delay);

            constexpr std::size_t kImpulseAt = 100;
            const std::size_t irLength = kImpulseAt + static_cast<std::size_t>(delay) + 4096;
            Channel impulse(irLength, 0.0f);
            impulse[kImpulseAt] = 0.5f;
            const Buffer impulseIn{impulse, impulse};
            const auto renderImpulse = [&](int padDelay) {
                DryWetMix mixer;
                prepareSettled(mixer, rate, 2, 0.5f);
                return renderMix(mixer, throughPad(impulseIn, padDelay),
                                 throughPureDelay(impulseIn, delay, rate),
                                 fixedSchedule(irLength, kMaxBlock), {})
                    .output;
            };
            const Buffer aligned = renderImpulse(delay);
            Channel ir = aligned[0];
            for (float &sample : ir)
                sample *= 2.0f;
            const CombResult response =
                responseDeviation(ir, kImpulseAt + static_cast<std::size_t>(delay), rate);
            INFO("aligned: worst |response| " << response.worstDb << " dB at " << response.atHz
                                              << " Hz");
            CHECK(response.worstDb <= kResponsePassDb);
            worstDb = std::max(worstDb, response.worstDb);

            // Control: the same measurement with the dry two samples late must see the comb.
            const Buffer misaligned = renderImpulse(delay + 2);
            Channel combIr = misaligned[0];
            for (float &sample : combIr)
                sample *= 2.0f;
            const CombResult comb =
                responseDeviation(combIr, kImpulseAt + static_cast<std::size_t>(delay) + 1, rate);
            INFO("misaligned control: worst |response| " << comb.worstDb << " dB");
            CHECK(comb.worstDb > kResponsePassDb);
            weakestControlDb = std::min(weakestControlDb, comb.worstDb);

            const Buffer input = programSignal(rate, 2, seed + 2);
            const std::size_t length = lengthOf(input);
            const Buffer expected = delayedBy(input, delay);
            const Buffer dry = throughPad(input, delay);
            const Buffer wet = throughPureDelay(input, delay, rate);
            for (const bool automate : {false, true}) {
                INFO((automate ? "mix automated 0-100% (dry == wet, so any mix must null)"
                               : "mix 50% settled"));
                DryWetMix mixer;
                prepareSettled(mixer, rate, 2, 0.5f);
                const MixRun run =
                    renderMix(mixer, dry, wet, randomSchedule(length, kMaxBlock, seed),
                              automate ? randomAutomation(rng, length, 777)
                                       : std::vector<MixRequest>{});
                const double residual = maxAbsDifference(run.output, expected);
                INFO("null residual " << toDb(residual) << " dBFS");
                CHECK(residual <= kNullTolerance);
                CHECK(run.allocations == 0u);
                worstNull = std::max(worstNull, residual);
            }
        }
    }
    std::cout << "[dry_wet_mix_no_comb] worst |response| " << worstDb << " dB (pass "
              << kResponsePassDb << ", target " << kResponseTargetDb << "), worst null "
              << toDb(worstNull) << " dBFS (pass -120), weakest misaligned control "
              << weakestControlDb << " dB (must exceed " << kResponsePassDb << ")" << std::endl;
}

TEST_CASE("dry_wet_mix_law: settled mix is the linear-gain crossfade (1 - m) dry + m wet",
          "[dry_wet_mix_law]") {
    const std::uint64_t seed = mixSeed();
    INFO("seed " << seed);
    Rng rng(seed ^ 0x1A3);
    double worst = 0.0;
    for (const double rate : kMixRates) {
        const auto [dry, wet] = programPair(rate, 2, seed + 3, seed + 4);
        for (const float mix : {0.1f, 0.25f, 0.5f, 0.75f, 0.9f, static_cast<float>(rng.uniform())}) {
            INFO("rate " << rate << ", mix " << mix);
            DryWetMix mixer;
            prepareSettled(mixer, rate, 2, mix);
            const MixRun run =
                renderMix(mixer, dry, wet, randomSchedule(lengthOf(dry), kMaxBlock, seed), {});
            const double residual = lawResidual(dry, wet, run.output, mix);
            INFO("law residual " << toDb(residual) << " dBFS");
            CHECK(residual <= kNullTolerance);
            worst = std::max(worst, residual);
        }
    }
    std::cout << "[dry_wet_mix_law] worst residual against the linear crossfade " << toDb(worst)
              << " dBFS (pass -120)" << std::endl;
}

TEST_CASE("dry_wet_mix_smoothing: a step ramps over the smoothing time, no zipper, no click",
          "[dry_wet_mix_smoothing]") {
    const std::uint64_t seed = mixSeed();
    INFO("seed " << seed);
    Rng rng(seed ^ 0x5300);
    double worstStep = 0.0;
    double worstClick = 0.0;
    const std::vector<std::optional<double>> smoothings{std::nullopt, 5.0, 50.0,
                                                        rng.uniform(2.0, 100.0)};
    const auto withinMix = [](double value, double target) {
        return std::abs(value - target) <= kMixTolerance;
    };
    for (const double rate : kMixRates) {
        for (const std::optional<double> &smoothing : smoothings) {
            const double ms = smoothing.value_or(kDefaultSmoothingMs);
            const double n = smoothingSamples(rate, ms);
            const std::pair<float, float> steps[] = {
                {1.0f, 0.0f},
                {0.0f, 1.0f},
                {0.3f, 0.8f},
                {0.8f, 0.75f},
                {static_cast<float>(rng.uniform()), static_cast<float>(rng.uniform())}};
            for (const auto &[from, to] : steps) {
                const auto start = static_cast<std::size_t>(rng.uniformInt(600, 3000));
                const std::size_t length = start + static_cast<std::size_t>(3.0 * n) + 1000;
                // Channel 0: dry 0, wet 1, so the output is the mix trajectory itself.
                // Channel 1: uncorrelated program material for the click check.
                Rng noise(seed + 5);
                const Buffer dry{Channel(length, 0.0f), whiteNoise(noise, length, 0.5)};
                const Buffer wet{Channel(length, 1.0f),
                                 sine(rate, length, 997.0 * rng.uniform(0.98, 1.02), 0.5)};
                INFO("rate " << rate << ", smoothing " << ms << " ms"
                             << (smoothing ? "" : " (default argument)") << ", mix " << from
                             << " -> " << to << " at sample " << start);
                const auto renderSteady = [&](float mix) {
                    DryWetMix steady;
                    prepareMix(steady, rate, smoothing);
                    steady.setMix(mix);
                    settle(steady, 2, rate, ms);
                    return renderMix(steady, dry, wet, fixedSchedule(length, kMaxBlock), {}).output;
                };
                const Buffer steadyFrom = renderSteady(from);
                const Buffer steadyTo = renderSteady(to);

                DryWetMix mixer;
                prepareMix(mixer, rate, smoothing);
                mixer.setMix(from);
                settle(mixer, 2, rate, ms);
                const MixRun run = renderMix(mixer, dry, wet,
                                             randomSchedule(length, kMaxBlock, seed), {{start, to}});
                CHECK(run.allocations == 0u);

                const std::vector<double> trajectory(run.output[0].begin(), run.output[0].end());
                const RampShape shape = analyzeRamp(trajectory, start, steadyFrom[0][0],
                                                    steadyTo[0][0], rate, ms, withinMix);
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
                if (std::abs(to - from) >= 0.1f)
                    CHECK_FALSE(shape.settledAtHalf);
                CHECK(shape.largestStepFraction <= kStepBoundTimesN / n);
                CHECK(click.peak <= kNullTolerance);
                const auto settled = start + static_cast<std::size_t>(settleDeadline(rate, ms));
                INFO("after the ramp the output must equal the never-switched output");
                CHECK(bitIdenticalIn(run.output, steadyTo, settled, length));

                worstStep = std::max(worstStep, shape.largestStepFraction * n);
                worstClick = std::max(worstClick, click.peak);
            }
        }
    }
    std::cout << "[dry_wet_mix_smoothing] worst largest step " << worstStep << " / N (bound "
              << kStepBoundTimesN << " / N), worst click level " << toDb(worstClick)
              << " dBFS (pass -120)" << std::endl;
}

TEST_CASE("dry_wet_mix_smoothing: a new target during a ramp glides on without a click",
          "[dry_wet_mix_smoothing]") {
    const std::uint64_t seed = mixSeed();
    INFO("seed " << seed);
    Rng rng(seed ^ 0x7E7);
    for (const double rate : kMixRates) {
        const double n = smoothingSamples(rate, kDefaultSmoothingMs);
        const float a = static_cast<float>(rng.uniform());
        const float b = static_cast<float>(rng.uniform());
        const float c = static_cast<float>(rng.uniform());
        const auto first = static_cast<std::size_t>(rng.uniformInt(600, 3000));
        const std::size_t second = first + static_cast<std::size_t>(n / 3.0);
        const std::size_t length = second + static_cast<std::size_t>(3.0 * n) + 1000;
        Rng noise(seed + 6);
        const Buffer dry{whiteNoise(noise, length, 0.5), whiteNoise(noise, length, 0.5)};
        const Buffer wet{sine(rate, length, 440.0, 0.5), sine(rate, length, 3000.0, 0.5)};
        INFO("rate " << rate << ", mix " << a << " -> " << b << " at " << first << ", -> " << c
                     << " at " << second);
        const auto renderSteady = [&](float mix) {
            DryWetMix steady;
            prepareSettled(steady, rate, 2, mix);
            return renderMix(steady, dry, wet, fixedSchedule(length, kMaxBlock), {}).output;
        };
        const Buffer steadyA = renderSteady(a);
        const Buffer steadyB = renderSteady(b);
        const Buffer steadyC = renderSteady(c);
        DryWetMix mixer;
        prepareSettled(mixer, rate, 2, a);
        const MixRun run = renderMix(mixer, dry, wet, randomSchedule(length, kMaxBlock, seed),
                                     {{first, b}, {second, c}});
        const Excess click = envelopeExcess(run.output, {&steadyA, &steadyB, &steadyC}, 0, length);
        INFO("click level " << toDb(click.peak) << " dBFS at sample " << click.index);
        CHECK(click.peak <= kNullTolerance);
        const auto settled =
            second + static_cast<std::size_t>(settleDeadline(rate, kDefaultSmoothingMs));
        CHECK(bitIdenticalIn(run.output, steadyC, settled, length));
        CHECK(run.allocations == 0u);
    }
}

TEST_CASE("dry_wet_mix_robustness: dsp-metrics correctness checks under automation",
          "[dry_wet_mix_robustness]") {
    const std::uint64_t seed = mixSeed();
    INFO("seed " << seed);
    Rng rng(seed ^ 0xB0B);
    constexpr double kRate = 48000.0;

    SECTION("no allocation in process, setMix or reset") {
        const auto [dry, wet] = programPair(kRate, 2, seed + 7, seed + 8);
        const std::size_t length = lengthOf(dry);
        DryWetMix mixer;
        mixer.prepare(kRate, kMaxBlock, kMixChannels);
        const MixRun run = renderMix(mixer, dry, wet, randomSchedule(length, kMaxBlock, seed),
                                     randomAutomation(rng, length, 97));
        CHECK(run.allocations == 0u);
        AllocationScope scope;
        mixer.reset();
        mixer.setMix(0.3f);
        CHECK(scope.count() == 0u);
    }

    SECTION("block-size invariance under automation") {
        for (const double rate : kSampleRates) {
            INFO("rate " << rate);
            const auto [dry, wet] = programPair(rate, 2, seed + 9, seed + 10);
            const std::size_t length = lengthOf(dry);
            const std::vector<MixRequest> automation = randomAutomation(rng, length, 331);
            const auto renderWith = [&](const BlockSchedule &schedule) {
                DryWetMix mixer;
                mixer.prepare(rate, kMaxBlock, kMixChannels);
                return renderMix(mixer, dry, wet, schedule, automation).output;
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
        const auto [dry, wet] = programPair(kRate, 2, seed + 11, seed + 12);
        const std::size_t length = lengthOf(dry);
        const std::vector<MixRequest> automation = randomAutomation(rng, length, 211);
        const BlockSchedule schedule = randomSchedule(length, kMaxBlock, seed);
        DryWetMix first;
        DryWetMix second;
        first.prepare(kRate, kMaxBlock, kMixChannels);
        second.prepare(kRate, kMaxBlock, kMixChannels);
        const Buffer a = renderMix(first, dry, wet, schedule, automation).output;
        const Buffer b = renderMix(second, dry, wet, schedule, automation).output;
        INFO(describeDifference(a, b));
        CHECK(bitIdentical(a, b));
    }

    SECTION("reset() then the same input equals a fresh instance") {
        const auto [dirtyDry, dirtyWet] = programPair(kRate, 2, seed + 13, seed + 14);
        const auto [dry, wet] = programPair(kRate, 2, seed + 15, seed + 16);
        const std::size_t length = lengthOf(dry);
        for (const float mix : {0.0f, 1.0f, 0.5f, static_cast<float>(rng.uniform())}) {
            INFO("mix " << mix);
            DryWetMix fresh;
            fresh.prepare(kRate, kMaxBlock, kMixChannels);
            fresh.setMix(mix);
            fresh.reset();
            const Buffer expected =
                renderMix(fresh, dry, wet, fixedSchedule(length, 64), {}).output;

            DryWetMix used;
            used.prepare(kRate, kMaxBlock, kMixChannels);
            const std::size_t dirtyLength = lengthOf(dirtyDry);
            std::vector<MixRequest> automation = randomAutomation(rng, dirtyLength, 157);
            automation.push_back({dirtyLength - 10, 1.0f - mix});
            renderMix(used, dirtyDry, dirtyWet, randomSchedule(dirtyLength, kMaxBlock, seed),
                      automation);
            used.setMix(mix);
            used.reset();
            const Buffer afterReset =
                renderMix(used, dry, wet, fixedSchedule(length, 64), {}).output;
            INFO(describeDifference(expected, afterReset));
            CHECK(bitIdentical(expected, afterReset));
        }
    }

    SECTION("every channel follows the same mix trajectory (1, 2, 8 channels vs mono runs)") {
        for (const int channels : {1, 2, kMixChannels}) {
            INFO("channels " << channels);
            const auto [dry, wet] = programPair(kRate, channels, seed + 17, seed + 18);
            const std::size_t length = lengthOf(dry);
            const std::vector<MixRequest> automation = randomAutomation(rng, length, 401);
            const BlockSchedule schedule = randomSchedule(length, kMaxBlock, seed);
            DryWetMix multi;
            multi.prepare(kRate, kMaxBlock, kMixChannels);
            const Buffer together = renderMix(multi, dry, wet, schedule, automation).output;
            for (std::size_t c = 0; c < dry.size(); ++c) {
                INFO("channel " << c);
                DryWetMix mono;
                mono.prepare(kRate, kMaxBlock, kMixChannels);
                const Buffer alone =
                    renderMix(mono, {dry[c]}, {wet[c]}, schedule, automation).output;
                CHECK(bitIdentical(alone, {together[c]}));
            }
        }
    }

    SECTION("silence in, silence out, under any automation") {
        const std::size_t length = samplesFor(kRate, 0.5);
        const Buffer zeros(2, Channel(length, 0.0f));
        DryWetMix mixer;
        mixer.prepare(kRate, kMaxBlock, kMixChannels);
        const MixRun run = renderMix(mixer, zeros, zeros, randomSchedule(length, kMaxBlock, seed),
                                     randomAutomation(rng, length, 53));
        CHECK(maxAbs(run.output) == 0.0);
    }

    SECTION("extreme automation and extreme input: finite, between dry and wet, recovers") {
        const std::size_t length = samplesFor(kRate, 0.25);
        const float extremes[] = {kInf, -kInf, 1.0e30f, -1.0e30f, -1.0f, -0.5f, 1.5f, 2.0f,
                                  0.0f, 1.0f};
        std::vector<MixRequest> automation;
        for (std::size_t i = 0; i < length; i += static_cast<std::size_t>(rng.uniformInt(1, 3))) {
            const bool pickExtreme = rng.uniform() < 0.5;
            const float mix = pickExtreme ? extremes[rng.uniformInt(0, 9)]
                                          : static_cast<float>(rng.uniform(-2.0, 3.0));
            automation.push_back({i, mix});
        }
        const std::vector<std::tuple<const char *, Buffer, Buffer>> inputs{
            {"+12 dBFS sine vs inverted",
             replicateChannel(sine(kRate, length, 1000.0, dbToGain(12.0)), 2),
             replicateChannel(sine(kRate, length, 1000.0, -dbToGain(12.0)), 2)},
            {"full-scale square vs impulses",
             replicateChannel(square(kRate, length, 100.0, 1.0), 2),
             replicateChannel(impulses(length, 101, 1.0), 2)},
            {"program", programPair(kRate, 2, seed + 19, seed + 20).first,
             programPair(kRate, 2, seed + 19, seed + 20).second}};
        for (const auto &[name, dry, wet] : inputs) {
            for (const bool singleSample : {true, false}) {
                INFO(name << ", " << (singleSample ? "block size 1" : "random blocks"));
                const std::size_t inputLength = lengthOf(dry);
                DryWetMix mixer;
                mixer.prepare(kRate, kMaxBlock, kMixChannels);
                const MixRun run = renderMix(mixer, dry, wet,
                                             singleSample
                                                 ? fixedSchedule(inputLength, 1)
                                                 : randomSchedule(inputLength, kMaxBlock, seed),
                                             automation);
                CHECK(allFinite(run.output));
                const double excess = crossfadeEnvelopeExcess(dry, wet, run.output);
                INFO("worst excess outside [dry, wet] " << toDb(excess) << " dB re max(1, |x|)");
                CHECK(excess <= kNullTolerance);
                CHECK(run.allocations == 0u);

                mixer.setMix(1.0f);
                settle(mixer, 2, kRate, kDefaultSmoothingMs);
                const MixRun recovered =
                    renderMix(mixer, dry, wet, fixedSchedule(inputLength, 64), {});
                INFO("recovery at 100%: " << describeDifference(wet, recovered.output));
                CHECK(bitIdentical(wet, recovered.output));
            }
        }
    }

    SECTION("NaN mix request (report only: the job does not define it)") {
        const auto [dry, wet] = programPair(kRate, 2, seed + 21, seed + 22);
        DryWetMix mixer;
        mixer.prepare(kRate, kMaxBlock, kMixChannels);
        const MixRun run = renderMix(mixer, dry, wet, fixedSchedule(lengthOf(dry), 64),
                                     {{100, std::numeric_limits<float>::quiet_NaN()}});
        std::cout << "[dry_wet_mix_robustness] setMix(NaN): output "
                  << (allFinite(run.output) ? "finite" : "NOT finite") << " (report only)"
                  << std::endl;
    }
}
