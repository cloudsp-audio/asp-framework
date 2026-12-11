#include "common/DeviceHarness.h"

#include "common/AllocationCounter.h"

#include <catch2/catch_get_random_seed.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <iomanip>
#include <sstream>
#include <utility>

namespace analog_test {

namespace {

// dsp-metrics "Optimization null tolerance": two outputs count as the same within -120 dBFS.
const double kNullTolerance = dbToGain(-120.0);
// dsp-metrics "DC": output DC offset <= -90 dBFS.
const double kMaxDcOffset = dbToGain(-90.0);

constexpr int kStandardBlockSizes[] = {1, 7, 64, 512};

std::uint64_t harnessSeed() { return 0xA5A5A5A500000000ull ^ Catch::getSeed(); }

std::size_t tailOf(const analog::DeviceProcessor &device) {
    return static_cast<std::size_t>(std::max(0, device.getTailSamples()));
}

Buffer replicate(const Channel &channel, int numChannels) {
    return Buffer(static_cast<std::size_t>(numChannels), channel);
}

Buffer joined(const Buffer &a, const Buffer &b) {
    Buffer out;
    for (std::size_t c = 0; c < a.size(); ++c)
        out.push_back(concat({a[c], b[c]}));
    return out;
}

Buffer renderFresh(const DeviceUnderTest &dut, double sampleRate, const Buffer &input,
                   const BlockSchedule &schedule) {
    const auto device = makePrepared(dut, sampleRate, static_cast<int>(input.size()));
    return render(*device, input, schedule);
}

void checkFiniteAndNoResets(const DeviceUnderTest &dut, std::uint64_t seed) {
    for (const double sampleRate : kSampleRates) {
        INFO("sample rate " << sampleRate);
        const auto device = makePrepared(dut, sampleRate, dut.numChannels);
        const Buffer input = programSignal(sampleRate, dut.numChannels, seed);
        const Buffer out = render(*device, input, fixedSchedule(lengthOf(input), 64));
        CHECK(allFinite(out));
        CHECK_FALSE(anySubnormal(out));
        CHECK(device->getStageResetCount() == 0u);
    }
}

void checkBlockSizeInvariance(const DeviceUnderTest &dut, std::uint64_t seed) {
    for (const double sampleRate : kSampleRates) {
        INFO("sample rate " << sampleRate);
        const Buffer input = programSignal(sampleRate, dut.numChannels, seed);
        const std::size_t length = lengthOf(input);
        const Buffer reference = renderFresh(dut, sampleRate, input, fixedSchedule(length, 1));

        std::vector<int> sizes(std::begin(kStandardBlockSizes), std::end(kStandardBlockSizes));
        sizes.push_back(dut.maxBlockSize);
        for (const int blockSize : sizes) {
            INFO("block size " << blockSize);
            const Buffer out =
                renderFresh(dut, sampleRate, input, fixedSchedule(length, blockSize));
            INFO(describeDifference(reference, out));
            CHECK(bitIdentical(reference, out));
        }

        INFO("random block schedule");
        const Buffer out =
            renderFresh(dut, sampleRate, input, randomSchedule(length, dut.maxBlockSize, seed));
        INFO(describeDifference(reference, out));
        CHECK(bitIdentical(reference, out));
    }
}

void checkDeterminism(const DeviceUnderTest &dut, std::uint64_t seed) {
    for (const double sampleRate : kSampleRates) {
        INFO("sample rate " << sampleRate);
        const Buffer input = programSignal(sampleRate, dut.numChannels, seed);
        const BlockSchedule schedule = randomSchedule(lengthOf(input), dut.maxBlockSize, seed);
        const Buffer first = renderFresh(dut, sampleRate, input, schedule);
        const Buffer second = renderFresh(dut, sampleRate, input, schedule);
        INFO(describeDifference(first, second));
        CHECK(bitIdentical(first, second));
    }
}

void checkResetEqualsFresh(const DeviceUnderTest &dut, std::uint64_t seed) {
    for (const double sampleRate : kSampleRates) {
        INFO("sample rate " << sampleRate);
        const auto device = makePrepared(dut, sampleRate, dut.numChannels);
        const Channel loud =
            logSweep(sampleRate, samplesFor(sampleRate, 0.3), 20.0, 20000.0, dbToGain(12.0));
        const Buffer dirty = replicate(loud, dut.numChannels);
        render(*device, dirty, fixedSchedule(lengthOf(dirty), 64));
        device->reset();

        const Buffer input = programSignal(sampleRate, dut.numChannels, seed + 1);
        const BlockSchedule schedule = fixedSchedule(lengthOf(input), 64);
        const Buffer afterReset = render(*device, input, schedule);
        const Buffer fresh = renderFresh(dut, sampleRate, input, schedule);
        INFO(describeDifference(fresh, afterReset));
        CHECK(bitIdentical(fresh, afterReset));
        CHECK(device->getStageResetCount() == 0u);
    }
}

void checkReprepareEqualsFresh(const DeviceUnderTest &dut, std::uint64_t seed) {
    const std::pair<double, double> rateChanges[] = {{48000.0, 96000.0}, {192000.0, 44100.0}};
    for (const auto &[firstRate, secondRate] : rateChanges) {
        INFO("prepare " << firstRate << " then " << secondRate);
        const auto device = makePrepared(dut, firstRate, dut.numChannels);
        const Buffer firstInput = programSignal(firstRate, dut.numChannels, seed);
        render(*device, firstInput, fixedSchedule(lengthOf(firstInput), 64));
        device->prepare(secondRate, dut.maxBlockSize, dut.numChannels);

        const Buffer input = programSignal(secondRate, dut.numChannels, seed + 2);
        const BlockSchedule schedule = fixedSchedule(lengthOf(input), 64);
        const Buffer reprepared = render(*device, input, schedule);
        const Buffer fresh = renderFresh(dut, secondRate, input, schedule);
        INFO(describeDifference(fresh, reprepared));
        CHECK(bitIdentical(fresh, reprepared));
    }
}

void checkInterleavedInstances(const DeviceUnderTest &dut, std::uint64_t seed) {
    for (const double sampleRate : kSampleRates) {
        INFO("sample rate " << sampleRate);
        const Buffer inputA = programSignal(sampleRate, dut.numChannels, seed + 3);
        const Buffer inputB = programSignal(sampleRate, dut.numChannels, seed + 4);
        const auto deviceA = makePrepared(dut, sampleRate, dut.numChannels);
        const auto deviceB = makePrepared(dut, sampleRate, dut.numChannels);
        BlockRenderer rendererA(*deviceA, inputA);
        BlockRenderer rendererB(*deviceB, inputB);
        while (!rendererA.finished() || !rendererB.finished()) {
            rendererA.step(64);
            rendererB.step(64);
        }
        const Buffer separateA =
            renderFresh(dut, sampleRate, inputA, fixedSchedule(lengthOf(inputA), 64));
        const Buffer separateB =
            renderFresh(dut, sampleRate, inputB, fixedSchedule(lengthOf(inputB), 64));
        CHECK(bitIdentical(separateA, rendererA.output()));
        CHECK(bitIdentical(separateB, rendererB.output()));
    }
}

void checkSilence(const DeviceUnderTest &dut, std::uint64_t seed) {
    for (const double sampleRate : kSampleRates) {
        INFO("sample rate " << sampleRate);
        const auto device = makePrepared(dut, sampleRate, dut.numChannels);
        const std::size_t oneSecond = samplesFor(sampleRate, 1.0);
        const Buffer zeros = replicate(silence(oneSecond), dut.numChannels);
        const Buffer fromFresh = render(*device, zeros, fixedSchedule(oneSecond, 64));
        INFO("fresh instance, peak " << maxAbs(fromFresh));
        CHECK(maxAbs(fromFresh) <= dut.silenceMaxAbs);
        CHECK_FALSE(anySubnormal(fromFresh));

        const auto decaying = makePrepared(dut, sampleRate, dut.numChannels);
        const Buffer program = programSignal(sampleRate, dut.numChannels, seed);
        const std::size_t settle = tailOf(*decaying) + oneSecond;
        const Buffer input = joined(program, replicate(silence(settle), dut.numChannels));
        const Buffer out = render(*decaying, input, fixedSchedule(lengthOf(input), 64));
        const std::size_t silentFrom = lengthOf(program) + tailOf(*decaying);
        INFO("after program + tail, peak " << maxAbs(out, silentFrom));
        CHECK(maxAbs(out, silentFrom) <= dut.silenceMaxAbs);
        CHECK_FALSE(anySubnormal(out));
    }
}

void checkSubnormalInput(const DeviceUnderTest &dut, std::uint64_t seed) {
    for (const double sampleRate : kSampleRates) {
        INFO("sample rate " << sampleRate);
        Rng rng(seed ^ 0x5B5B);
        Buffer input;
        for (int c = 0; c < dut.numChannels; ++c)
            input.push_back(subnormals(rng, samplesFor(sampleRate, 0.25)));
        const auto device = makePrepared(dut, sampleRate, dut.numChannels);
        const Buffer out = render(*device, input, fixedSchedule(lengthOf(input), 64));
        CHECK(allFinite(out));
        if (dut.passesInputThrough)
            SUCCEED("device declared pass-through; it must output subnormal input unchanged");
        else
            CHECK_FALSE(anySubnormal(out));
        CHECK(device->getStageResetCount() == 0u);
    }
}

void checkNoAddedDc(const DeviceUnderTest &dut, std::uint64_t seed) {
    for (const double sampleRate : kSampleRates) {
        INFO("sample rate " << sampleRate);
        Rng rng(seed ^ 0xDC);
        const std::size_t length = samplesFor(sampleRate, 2.0);
        Buffer input;
        for (int c = 0; c < dut.numChannels; ++c)
            input.push_back(withoutMean(added(sine(sampleRate, length, 997.0, dbToGain(-6.0)),
                                              whiteNoise(rng, length, dbToGain(-20.0)))));
        const auto device = makePrepared(dut, sampleRate, static_cast<int>(input.size()));
        const Buffer out = render(*device, input, fixedSchedule(length, 64));
        // Plan shared/oversampling-phase-modes T11: output sample n + latency answers input
        // sample n, so the output mean is taken over [latency, length) and compared with the
        // input mean over [0, length - latency). Without this, a latent pure delay "adds" DC
        // equal to the input's cut-off end (about -82 dBFS for a 100-sample latency).
        const auto latency = static_cast<std::size_t>(
            std::clamp(device->getLatencySamples(), 0, static_cast<int>(length) / 2));
        const std::size_t span = length - latency;
        for (std::size_t c = 0; c < out.size(); ++c) {
            double outSum = 0.0;
            double inSum = 0.0;
            for (std::size_t i = 0; i < span; ++i) {
                outSum += out[c][latency + i];
                inSum += input[c][i];
            }
            const double dc = std::abs((outSum - inSum) / static_cast<double>(span));
            INFO("channel " << c << " DC offset " << gainToDb(dc) << " dBFS (latency " << latency
                            << ")");
            CHECK(dc <= kMaxDcOffset);
        }
    }
}

std::vector<std::pair<const char *, Channel>> extremeSignals(double sampleRate) {
    const std::size_t length = samplesFor(sampleRate, 0.5);
    const double plus12 = dbToGain(12.0);
    std::vector<std::pair<const char *, Channel>> signals;
    signals.emplace_back("+12 dBFS sine 1 kHz", sine(sampleRate, length, 1000.0, plus12));
    signals.emplace_back("+12 dBFS log sweep", logSweep(sampleRate, length, 20.0, 20000.0, plus12));
    signals.emplace_back("0 dBFS square 100 Hz", square(sampleRate, length, 100.0, 1.0));
    signals.emplace_back("0 dBFS impulses", impulses(length, 4801, 1.0));
    signals.emplace_back("+12 dBFS impulses", impulses(length, 4801, plus12));
    return signals;
}

void checkExtremeInputRecovers(const DeviceUnderTest &dut, std::uint64_t seed) {
    for (const double sampleRate : kSampleRates) {
        for (const auto &[name, extreme] : extremeSignals(sampleRate)) {
            INFO("sample rate " << sampleRate << ", " << name);
            const auto device = makePrepared(dut, sampleRate, dut.numChannels);
            const std::size_t settle = extreme.size() + tailOf(*device);
            const Buffer program = programSignal(sampleRate, dut.numChannels, seed);
            const Buffer hit = joined(
                replicate(concat({extreme, silence(tailOf(*device))}), dut.numChannels), program);
            const Buffer quiet = joined(replicate(silence(settle), dut.numChannels), program);

            const Buffer afterHit = render(*device, hit, fixedSchedule(lengthOf(hit), 64));
            CHECK(allFinite(afterHit));
            CHECK(device->getStageResetCount() == 0u);

            const Buffer afterQuiet =
                renderFresh(dut, sampleRate, quiet, fixedSchedule(lengthOf(quiet), 64));
            const double difference = maxAbsDifference(afterHit, afterQuiet, settle);
            INFO("difference after recovery " << gainToDb(difference) << " dBFS");
            CHECK(difference <= kNullTolerance);
        }
    }
}

void checkZeroAndOneSampleBlocks(const DeviceUnderTest &dut, std::uint64_t seed) {
    for (const double sampleRate : kSampleRates) {
        INFO("sample rate " << sampleRate);
        const auto device = makePrepared(dut, sampleRate, dut.numChannels);
        constexpr float kSentinel = 0.123f;
        Buffer sentinel = replicate(Channel(16, kSentinel), dut.numChannels);
        std::array<float *, kMaxChannels> pointers{};
        for (std::size_t c = 0; c < sentinel.size(); ++c)
            pointers[c] = sentinel[c].data();
        device->process(pointers.data(), dut.numChannels, 0);
        CHECK(bitIdentical(sentinel, replicate(Channel(16, kSentinel), dut.numChannels)));

        const Buffer input = programSignal(sampleRate, dut.numChannels, seed);
        const std::size_t length = lengthOf(input);
        const Buffer reference = renderFresh(dut, sampleRate, input, fixedSchedule(length, 512));
        const Buffer afterEmptyCall = render(*device, input, fixedSchedule(length, 512));
        CHECK(bitIdentical(reference, afterEmptyCall));

        BlockSchedule zeroOne;
        for (std::size_t i = 0; i < length; ++i) {
            zeroOne.push_back(0);
            zeroOne.push_back(1);
        }
        const Buffer out = renderFresh(dut, sampleRate, input, zeroOne);
        INFO(describeDifference(reference, out));
        CHECK(bitIdentical(reference, out));
    }
}

void checkNoAllocationInProcess(const DeviceUnderTest &dut, std::uint64_t seed) {
    {
        AllocationScope probe;
        void *pointer = ::operator new(64);
        ::operator delete(pointer);
        INFO("allocation counter self-check");
        REQUIRE(probe.count() >= 2u);
    }
    for (const double sampleRate : kSampleRates) {
        INFO("sample rate " << sampleRate);
        const Buffer input = programSignal(sampleRate, dut.numChannels, seed);
        const std::size_t length = lengthOf(input);
        const BlockSchedule schedules[] = {fixedSchedule(length, 1), fixedSchedule(length, 64),
                                           fixedSchedule(length, dut.maxBlockSize),
                                           randomSchedule(length, dut.maxBlockSize, seed)};
        for (const BlockSchedule &schedule : schedules) {
            const auto device = makePrepared(dut, sampleRate, dut.numChannels);
            BlockRenderer renderer(*device, input);
            renderer.run(schedule);
            INFO("first block size " << schedule.front());
            CHECK(renderer.allocationEvents() == 0u);
        }
    }
}

void checkChannelHandling(const DeviceUnderTest &dut, std::uint64_t seed) {
    if (dut.numChannels < 2 || !dut.channelsSymmetric) {
        SUCCEED("device declared asymmetric or mono; channel symmetry checks do not apply");
        return;
    }
    for (const double sampleRate : kSampleRates) {
        INFO("sample rate " << sampleRate);
        const Buffer stereoIn = programSignal(sampleRate, 2, seed);
        const BlockSchedule schedule = fixedSchedule(lengthOf(stereoIn), 64);
        const Buffer stereoOut = renderFresh(dut, sampleRate, stereoIn, schedule);

        const Buffer swappedOut =
            renderFresh(dut, sampleRate, {stereoIn[1], stereoIn[0]}, schedule);
        INFO("swapped channels");
        CHECK(bitIdentical(swappedOut, {stereoOut[1], stereoOut[0]}));

        const Buffer sameOut = renderFresh(dut, sampleRate, {stereoIn[0], stereoIn[0]}, schedule);
        INFO("identical channels");
        CHECK(bitIdentical({sameOut[0]}, {sameOut[1]}));

        const Buffer monoOut = renderFresh(dut, sampleRate, {stereoIn[0]}, schedule);
        INFO("mono prepare");
        CHECK(bitIdentical(monoOut, {stereoOut[0]}));

        const auto stereoDevice = makePrepared(dut, sampleRate, 2);
        const Buffer partialOut = render(*stereoDevice, {stereoIn[0]}, schedule);
        INFO("stereo prepare, one channel processed");
        CHECK(bitIdentical(partialOut, {stereoOut[0]}));
    }
}

void checkTimeShift(const DeviceUnderTest &dut, std::uint64_t seed) {
    Rng rng(seed ^ 0x7155);
    for (const double sampleRate : kSampleRates) {
        const auto shift = static_cast<std::size_t>(rng.uniformInt(1, 997));
        INFO("sample rate " << sampleRate << ", shift " << shift);
        const Buffer input = programSignal(sampleRate, dut.numChannels, seed);
        Buffer shiftedInput;
        for (const Channel &channel : input)
            shiftedInput.push_back(delayed(channel, shift));
        const Buffer out = renderFresh(dut, sampleRate, input, fixedSchedule(lengthOf(input), 64));
        const Buffer shiftedOut =
            renderFresh(dut, sampleRate, shiftedInput, fixedSchedule(lengthOf(shiftedInput), 64));
        Buffer realigned;
        for (const Channel &channel : shiftedOut)
            realigned.emplace_back(channel.begin() + static_cast<std::ptrdiff_t>(shift),
                                   channel.end());
        INFO(describeDifference(out, realigned));
        CHECK(bitIdentical(out, realigned));
    }
}

} // namespace

BlockSchedule fixedSchedule(std::size_t length, int blockSize) {
    BlockSchedule schedule;
    const auto size = static_cast<std::size_t>(std::max(1, blockSize));
    for (std::size_t position = 0; position < length; position += size)
        schedule.push_back(static_cast<int>(std::min(size, length - position)));
    return schedule;
}

BlockSchedule randomSchedule(std::size_t length, int maxBlockSize, std::uint64_t seed) {
    Rng rng(seed ^ 0xB10C);
    BlockSchedule schedule;
    std::size_t position = 0;
    while (position < length) {
        const double pick = rng.uniform();
        int size = rng.uniformInt(1, maxBlockSize);
        if (pick < 0.1)
            size = 0;
        else if (pick < 0.3)
            size = 1;
        else if (pick < 0.45)
            size = maxBlockSize;
        const auto clamped = std::min(static_cast<std::size_t>(size), length - position);
        schedule.push_back(static_cast<int>(clamped));
        position += clamped;
    }
    schedule.push_back(0);
    return schedule;
}

std::unique_ptr<analog::DeviceProcessor> makePrepared(const DeviceUnderTest &dut, double sampleRate,
                                                      int numChannels) {
    auto device = dut.make();
    REQUIRE(device != nullptr);
    device->prepare(sampleRate, dut.maxBlockSize, numChannels);
    return device;
}

BlockRenderer::BlockRenderer(analog::DeviceProcessor &device, Buffer input)
    : device_(device), io_(std::move(input)) {
    REQUIRE(!io_.empty());
    REQUIRE(io_.size() <= static_cast<std::size_t>(kMaxChannels));
    for (const Channel &channel : io_)
        REQUIRE(channel.size() == io_.front().size());
}

std::size_t BlockRenderer::remaining() const noexcept { return io_.front().size() - position_; }

bool BlockRenderer::finished() const noexcept { return remaining() == 0; }

void BlockRenderer::step(int numSamples) {
    const std::size_t count =
        std::min(static_cast<std::size_t>(std::max(0, numSamples)), remaining());
    std::array<float *, kMaxChannels> pointers{};
    for (std::size_t c = 0; c < io_.size(); ++c)
        pointers[c] = io_[c].data() + position_;
    {
        AllocationScope scope;
        device_.process(pointers.data(), static_cast<int>(io_.size()), static_cast<int>(count));
        allocationEvents_ += scope.count();
    }
    position_ += count;
}

void BlockRenderer::run(const BlockSchedule &schedule) {
    for (const int size : schedule)
        step(size);
    REQUIRE(finished());
}

Buffer render(analog::DeviceProcessor &device, const Buffer &input, const BlockSchedule &schedule) {
    BlockRenderer renderer(device, input);
    renderer.run(schedule);
    return renderer.output();
}

Buffer programSignal(double sampleRate, int numChannels, std::uint64_t seed) {
    Rng rng(seed);
    const double levelOffsetDb = rng.uniform(-3.0, 3.0);
    const auto startOffset = static_cast<std::size_t>(rng.uniformInt(0, 999));
    Buffer out;
    for (int c = 0; c < numChannels; ++c) {
        Rng noiseRng(seed ^ (0x9E3779B97F4A7C15ull * static_cast<std::uint64_t>(c + 1)));
        const double channelShift = static_cast<double>(c);
        Channel channel = concat({
            silence(startOffset),
            logSweep(sampleRate, samplesFor(sampleRate, 0.25), 20.0, 20000.0, dbToGain(-6.0)),
            whiteNoise(noiseRng, samplesFor(sampleRate, 0.2), dbToGain(-12.0)),
            sine(sampleRate, samplesFor(sampleRate, 0.1), 1000.0 * (1.0 + 0.5 * channelShift),
                 dbToGain(-3.0), 0.3 * channelShift),
            silence(samplesFor(sampleRate, 0.05)),
            impulses(samplesFor(sampleRate, 0.1), 997, 0.5),
        });
        out.push_back(scaled(std::move(channel), dbToGain(levelOffsetDb)));
    }
    return out;
}

std::size_t lengthOf(const Buffer &buffer) { return buffer.empty() ? 0 : buffer.front().size(); }

bool bitIdentical(const Buffer &a, const Buffer &b) {
    if (a.size() != b.size())
        return false;
    for (std::size_t c = 0; c < a.size(); ++c) {
        if (a[c].size() != b[c].size())
            return false;
        for (std::size_t i = 0; i < a[c].size(); ++i)
            if (std::bit_cast<std::uint32_t>(a[c][i]) != std::bit_cast<std::uint32_t>(b[c][i]))
                return false;
    }
    return true;
}

std::string describeDifference(const Buffer &a, const Buffer &b) {
    std::ostringstream text;
    text << std::setprecision(9);
    if (a.size() != b.size()) {
        text << "channel count " << a.size() << " vs " << b.size();
        return text.str();
    }
    for (std::size_t c = 0; c < a.size(); ++c) {
        if (a[c].size() != b[c].size()) {
            text << "channel " << c << " length " << a[c].size() << " vs " << b[c].size();
            return text.str();
        }
        for (std::size_t i = 0; i < a[c].size(); ++i)
            if (std::bit_cast<std::uint32_t>(a[c][i]) != std::bit_cast<std::uint32_t>(b[c][i])) {
                text << "first difference: channel " << c << ", sample " << i << ": " << a[c][i]
                     << " vs " << b[c][i];
                return text.str();
            }
    }
    return "bit-identical";
}

bool allFinite(const Buffer &buffer) {
    for (const Channel &channel : buffer)
        for (const float sample : channel)
            if (!std::isfinite(sample))
                return false;
    return true;
}

bool anySubnormal(const Buffer &buffer) {
    for (const Channel &channel : buffer)
        for (const float sample : channel) {
            const std::uint32_t bits = std::bit_cast<std::uint32_t>(sample) & 0x7FFFFFFFu;
            if (bits != 0 && (bits & 0x7F800000u) == 0)
                return true;
        }
    return false;
}

double maxAbs(const Buffer &buffer, std::size_t from) {
    double peak = 0.0;
    for (const Channel &channel : buffer)
        for (std::size_t i = from; i < channel.size(); ++i) {
            const double magnitude = std::abs(static_cast<double>(channel[i]));
            if (!(magnitude <= peak))
                peak = magnitude;
        }
    return peak;
}

double maxAbsDifference(const Buffer &a, const Buffer &b, std::size_t from) {
    REQUIRE(a.size() == b.size());
    double worst = 0.0;
    for (std::size_t c = 0; c < a.size(); ++c) {
        REQUIRE(a[c].size() == b[c].size());
        for (std::size_t i = from; i < a[c].size(); ++i) {
            const double difference =
                std::abs(static_cast<double>(a[c][i]) - static_cast<double>(b[c][i]));
            if (!(difference <= worst))
                worst = difference;
        }
    }
    return worst;
}

void runDeviceRobustness(const DeviceUnderTest &dut) {
    REQUIRE(static_cast<bool>(dut.make));
    REQUIRE(dut.numChannels >= 1);
    REQUIRE(dut.numChannels <= kMaxChannels);
    REQUIRE(dut.maxBlockSize >= 512);
    const std::uint64_t seed = harnessSeed();
    INFO("harness seed " << seed);

    SECTION("no NaN or infinity; stage-reset counter stays 0") {
        checkFiniteAndNoResets(dut, seed);
    }
    SECTION("block-size invariance: 1, 7, 64, 512, max and a random schedule") {
        checkBlockSizeInvariance(dut, seed);
    }
    SECTION("determinism: two runs are bit-identical") { checkDeterminism(dut, seed); }
    SECTION("reset() then input equals a fresh instance") { checkResetEqualsFresh(dut, seed); }
    SECTION("prepare() at a new rate equals a fresh instance") {
        checkReprepareEqualsFresh(dut, seed);
    }
    SECTION("two interleaved instances equal two separate runs") {
        checkInterleavedInstances(dut, seed);
    }
    SECTION("silence in gives silence out") { checkSilence(dut, seed); }
    SECTION("subnormal input gives no subnormal output") { checkSubnormalInput(dut, seed); }
    SECTION("no added DC offset (<= -90 dBFS)") { checkNoAddedDc(dut, seed); }
    SECTION("extreme input stays finite and recovers") { checkExtremeInputRecovers(dut, seed); }
    SECTION("zero-sample and one-sample blocks") { checkZeroAndOneSampleBlocks(dut, seed); }
    SECTION("no heap allocation inside process()") { checkNoAllocationInProcess(dut, seed); }
    SECTION("channel handling: swap, identical, mono") { checkChannelHandling(dut, seed); }
    SECTION("time-shifted input gives time-shifted output") { checkTimeShift(dut, seed); }
}

} // namespace analog_test
