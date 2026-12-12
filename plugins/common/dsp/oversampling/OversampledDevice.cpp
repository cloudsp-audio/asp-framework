#include "dsp/oversampling/OversampledDevice.h"

#include "components/realtime/ScopedDenormalFlush.h"
#include "dsp/oversampling/OversamplingDesign.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <stdexcept>

namespace analog::shared {
namespace {

// Plan shared/oversampling-phase-modes T10: instance index 0 = 1x (both phases), then
// 1 + 2 x (stage count - 1) + phase choice index.
int indexOf(OversamplingSetting setting) noexcept {
    const int stages = stageCount(clampedToMax(setting.factor));
    return stages == 0 ? 0 : 1 + 2 * (stages - 1) + choiceIndexOf(setting.phase);
}

OversamplingSetting settingAt(int index) noexcept {
    if (index <= 0) {
        return {OversamplingFactor::x1, OversamplingPhase::ZeroLatency};
    }
    return {factorFromChoiceIndex(1 + (index - 1) / 2), phaseFromChoiceIndex((index - 1) % 2)};
}

int secondsToSamples(double seconds, double sampleRate) noexcept {
    const double samples = std::round(std::max(seconds, 0.0) * sampleRate);
    return std::isfinite(samples) ? static_cast<int>(std::min(samples, 1.0e9)) : 0;
}

bool allFinite(const float *const *io, int numChannels, int numSamples) noexcept {
    for (int channel = 0; channel < numChannels; ++channel) {
        for (int i = 0; i < numSamples; ++i) {
            if (!std::isfinite(io[channel][i])) {
                return false;
            }
        }
    }
    return true;
}

// Far above any real audio (+600 dBFS) and far below the level that overflows the halfbands
// (measured: between 1e38 and the largest float).
constexpr float maxInputMagnitude = 1.0e30f;

bool zeroUnusableInput(float *const *io, int numChannels, int numSamples) noexcept {
    bool found = false;
    for (int channel = 0; channel < numChannels; ++channel) {
        for (int i = 0; i < numSamples; ++i) {
            if (!(std::abs(io[channel][i]) <= maxInputMagnitude)) { // true for NaN too
                io[channel][i] = 0.0f;
                found = true;
            }
        }
    }
    return found;
}

// Base-rate samples for the halfbands to ring down from +120 dBFS to below the smallest normal
// float, where flush-to-zero makes the output exactly 0. A HIIR allpass section in z^-2 with
// coefficient a has poles of radius |a| per sample at its stage's low rate, so stage k (0 =
// base<->2x) decays by |a|^(2^k) per base-rate sample.
int halfbandRingSamples(OversamplingFactor factor) noexcept {
    double slowestPole = 0.0;
    for (int stage = 0; stage < stageCount(factor); ++stage) {
        for (const double coefficient : stageCoefficients(factor, stage)) {
            slowestPole = std::max(slowestPole, std::pow(std::abs(coefficient), 1 << stage));
        }
    }
    if (!(slowestPole > 0.0 && slowestPole < 1.0)) {
        return 0;
    }
    const double decayNepers = 146.0 * std::numbers::ln2; // 2^20 down to 2^-126
    constexpr double repeatedPoleMargin = 1.25;           // up and down stages share their poles
    return static_cast<int>(std::ceil(decayNepers / -std::log(slowestPole) * repeatedPoleMargin));
}

// Plan shared/oversampling-phase-modes T10: the FIR cascade's impulse response is symmetric about
// its delay, so it ends that many base-rate samples (rounded up) after the reported latency.
int ringSamples(OversamplingSetting setting) noexcept {
    if (setting.phase == OversamplingPhase::LinearPhase) {
        return computeFactorLatency(setting.factor, OversamplingPhase::LinearPhase, 0).baseSamples;
    }
    return halfbandRingSamples(setting.factor);
}

// The device reports at its own rate N x Fs; rounded up to whole base-rate samples.
int baseRateSettleSamples(const analog::DeviceProcessor &device,
                          OversamplingFactor factor) noexcept {
    const int settle = std::max(device.getSettleSamples(), 0);
    const int n = factorValue(factor);
    return settle / n + (settle % n != 0 ? 1 : 0);
}

} // namespace

OversampledDevice::OversampledDevice(const Factory &makeDevice,
                                     std::span<const std::string_view> parameterIds,
                                     OversampledDeviceConfig config)
    : config_(config), parameterIds_(parameterIds.begin(), parameterIds.end()),
      parameterValues_(parameterIds.size()), parameterSet_(parameterIds.size()) {
    if (!makeDevice) {
        throw std::invalid_argument("OversampledDevice: empty device factory");
    }
    for (Instance &instance : instances_) {
        instance.device = makeDevice();
        if (!instance.device) {
            throw std::invalid_argument("OversampledDevice: device factory returned null");
        }
    }
    for (std::atomic<bool> &set : parameterSet_) {
        set.store(false);
    }
    for (int index = 0; index < settingCount; ++index) {
        ringSamples_[static_cast<std::size_t>(index)] = ringSamples(settingAt(index));
    }
    publishState();
}

OversampledDevice::~OversampledDevice() = default;

void OversampledDevice::prepare(double sampleRate, int maxBlockSize, int numChannels) {
    sampleRate_ = sampleRate;
    maxBlockSize_ = std::max(maxBlockSize, 1);
    numChannels_ = std::clamp(numChannels, 1, maxChannels);

    // Plan option A: one shared high-rate scratch for every instance, sized for the highest factor.
    scratch_.assign(
        Oversampler::requiredScratchSize(maxOversamplingFactor, maxBlockSize_, numChannels_), 0.0f);
    std::array<int, settingCount> ownLatency{};
    for (int index = 0; index < settingCount; ++index) {
        const OversamplingSetting setting = settingAt(index);
        Instance &instance = instances_[static_cast<std::size_t>(index)];
        const int n = factorValue(setting.factor);
        instance.device->prepare(sampleRate * n, maxBlockSize_ * n, numChannels_);
        instance.oversampler.prepare(setting.factor, setting.phase, maxBlockSize_, numChannels_,
                                     instance.device->getLatencySamples(), scratch_);
        ownLatency[static_cast<std::size_t>(index)] = instance.oversampler.latencySamples();
    }

    // A capped factor runs (and so reports) as the factor it falls back to, in the same phase.
    int minLatency = ownLatency[0];
    maxLatency_.fill(ownLatency[0]);
    for (const OversamplingPhase phase : allOversamplingPhases) {
        for (const OversamplingFactor factor : allOversamplingFactors) {
            const OversamplingSetting setting{factor, phase};
            const int latency =
                ownLatency[static_cast<std::size_t>(indexOf(cappedSetting(setting)))];
            latencies_[static_cast<std::size_t>(indexOf(setting))].store(latency);
            minLatency = std::min(minLatency, latency);
            auto &phaseMax = maxLatency_[static_cast<std::size_t>(choiceIndexOf(phase))];
            phaseMax = std::max(phaseMax, latency);
        }
    }

    // Plan "Latency": the path in use is padded at the base rate by reported - latencyFor(active).
    const int padMaxDelay = *std::max_element(maxLatency_.begin(), maxLatency_.end()) - minLatency;
    fadeSamples_ = secondsToSamples(config_.switchFadeSeconds, sampleRate);
    fadeOutInSamples_ = secondsToSamples(config_.switchFadeOutInSeconds, sampleRate);
    fadeOutInCurve_.assign(static_cast<std::size_t>(fadeOutInSamples_), 1.0f);
    for (int k = 0; k + 1 < fadeOutInSamples_; ++k) {
        const double s = std::sin(0.5 * std::numbers::pi * static_cast<double>(k + 1) /
                                  static_cast<double>(fadeOutInSamples_));
        fadeOutInCurve_[static_cast<std::size_t>(k)] = static_cast<float>(s * s);
    }
    // The incoming pad must be filled with the incoming path's own output before it is heard.
    warmupSamples_ =
        std::max(secondsToSamples(config_.switchWarmupSeconds, sampleRate), padMaxDelay);
    incomingWarmupSamples_ = warmupSamples_;
    for (LatencyPad &pad : pads_) {
        pad.prepare(padMaxDelay, maxBlockSize_, numChannels_, fadeSamples_);
    }
    const auto baseSize =
        static_cast<std::size_t>(maxBlockSize_) * static_cast<std::size_t>(numChannels_);
    inputCopy_.assign(baseSize, 0.0f);
    incomingOutput_.assign(baseSize, 0.0f);

    prepared_ = true;
    resolveTarget();
    replayParameters(*instances_[static_cast<std::size_t>(indexOf(targetSetting_))].device);
    active_.store(indexOf(targetSetting_));
    reset();
}

void OversampledDevice::reset() noexcept {
    const int target = indexOf(targetSetting_);
    incoming_.store(noInstance);
    if (active_.load() != target) {
        active_.store(target);
        replayParameters(*instances_[static_cast<std::size_t>(target)].device);
    }
    phase_ = Phase::Idle;
    phaseRemaining_ = 0;
    activeSetting_ = targetSetting_;

    Instance &instance = instances_[static_cast<std::size_t>(target)];
    instance.device->reset();
    instance.oversampler.reset();
    pads_[static_cast<std::size_t>(activePad_)].setDelay(targetLatency_ -
                                                         latencyFor(targetSetting_));
    for (LatencyPad &pad : pads_) {
        pad.reset();
    }
    reportedLatency_ = targetLatency_;
    publishState();
}

void OversampledDevice::process(float *const *io, int numChannels, int numSamples) noexcept {
    const analog::realtime::ScopedDenormalFlush denormalGuard;
    if (io == nullptr || !prepared_) {
        return;
    }
    const int channels = std::clamp(numChannels, 0, numChannels_);
    std::array<float *, maxChannels> segment{};
    int offset = 0;
    while (offset < numSamples) {
        if (phase_ == Phase::Idle) {
            beginPendingChange();
        }
        int count = std::min(numSamples - offset, maxBlockSize_);
        if (phase_ != Phase::Idle) {
            count = std::min(count, phaseRemaining_);
        }
        for (int channel = 0; channel < channels; ++channel) {
            segment[static_cast<std::size_t>(channel)] = io[channel] + offset;
        }
        processSegment(segment.data(), channels, count);
        offset += count;
    }
}

bool OversampledDevice::setParameter(std::string_view id, double value) noexcept {
    for (std::size_t i = 0; i < parameterIds_.size(); ++i) {
        if (parameterIds_[i] == id) {
            parameterValues_[i].store(value);
            parameterSet_[i].store(true);
            break;
        }
    }
    // Plan "Parameters reach the right instance". seq_cst against startIncoming(): either this
    // call sees the incoming instance or the replay sees the cached value.
    const int active = active_.load();
    const int incoming = incoming_.load();
    const bool result =
        instances_[static_cast<std::size_t>(active)].device->setParameter(id, value);
    if (incoming != noInstance && incoming != active) {
        instances_[static_cast<std::size_t>(incoming)].device->setParameter(id, value);
    }
    return result;
}

int OversampledDevice::getLatencySamples() const noexcept {
    return diagnostics_.reportedLatency.load(std::memory_order_relaxed);
}

int OversampledDevice::getTailSamples() const noexcept {
    const int active = active_.load();
    const int n = factorValue(settingAt(active).factor);
    const int tail =
        std::max(instances_[static_cast<std::size_t>(active)].device->getTailSamples(), 0);
    return getLatencySamples() + (tail + n - 1) / n +
           ringSamples_[static_cast<std::size_t>(active)];
}

std::uint64_t OversampledDevice::getStageResetCount() const noexcept {
    std::uint64_t count = guardResets_;
    for (const Instance &instance : instances_) {
        count += instance.device->getStageResetCount();
    }
    return count;
}

void OversampledDevice::setTarget(OversamplingFactor factor, int reportedLatency,
                                  SwitchKind kind) noexcept {
    setTarget(OversamplingSetting{factor, OversamplingPhase::ZeroLatency}, reportedLatency, kind);
}

void OversampledDevice::setTarget(OversamplingSetting setting, int reportedLatency,
                                  SwitchKind kind) noexcept {
    setting.factor = clampedToMax(setting.factor);
    if (setting == requestedSetting_ && reportedLatency == requestedLatency_) {
        return;
    }
    requestedSetting_ = setting;
    requestedLatency_ = reportedLatency;
    requestedKind_ = kind;
    if (!prepared_) {
        return; // resolved by prepare(), which starts directly on it
    }
    resolveTarget();
    if (phase_ != Phase::Idle) {
        diagnostics_.retargetsDuringSwitch.fetch_add(1, std::memory_order_relaxed);
        if (kind == SwitchKind::Immediate) {
            // D-044: a mode flip does not wait; the running switch is dropped and its incoming
            // instance stops receiving parameters.
            incoming_.store(noInstance);
            phase_ = Phase::Idle;
            phaseRemaining_ = 0;
        }
    }
    publishState();
}

OversamplingSetting OversampledDevice::activeSetting() const noexcept {
    return {diagnostics_.activeFactor.load(std::memory_order_relaxed),
            diagnostics_.activePhase.load(std::memory_order_relaxed)};
}

OversamplingSetting OversampledDevice::targetSetting() const noexcept {
    return {diagnostics_.targetFactor.load(std::memory_order_relaxed),
            diagnostics_.targetPhase.load(std::memory_order_relaxed)};
}

OversamplingFactor OversampledDevice::activeFactor() const noexcept {
    return diagnostics_.activeFactor.load(std::memory_order_relaxed);
}

OversamplingFactor OversampledDevice::targetFactor() const noexcept {
    return diagnostics_.targetFactor.load(std::memory_order_relaxed);
}

int OversampledDevice::latencyFor(OversamplingSetting setting) const noexcept {
    return latencies_[static_cast<std::size_t>(indexOf(setting))].load();
}

int OversampledDevice::latencyFor(OversamplingFactor factor) const noexcept {
    return latencyFor(OversamplingSetting{factor, OversamplingPhase::ZeroLatency});
}

int OversampledDevice::latencyForPair(OversamplingFactor a, OversamplingFactor b) const noexcept {
    return std::max(latencyFor(a), latencyFor(b)); // D-041
}

// Plan Q2 / D-045: highest factor whose internal rate stays at or below maxInternalRate.
OversamplingFactor OversampledDevice::cappedFactor(OversamplingFactor factor) const noexcept {
    if (!(config_.maxInternalRate > 0.0) || !(sampleRate_ > 0.0)) {
        return factor;
    }
    int index = choiceIndexOf(factor);
    while (index > 0 &&
           sampleRate_ * factorValue(allOversamplingFactors[static_cast<std::size_t>(index)]) >
               config_.maxInternalRate) {
        --index;
    }
    return allOversamplingFactors[static_cast<std::size_t>(index)];
}

OversamplingSetting OversampledDevice::cappedSetting(OversamplingSetting setting) const noexcept {
    return {cappedFactor(setting.factor), setting.phase};
}

void OversampledDevice::resolveTarget() noexcept {
    targetSetting_ = cappedSetting(requestedSetting_);
    if (targetSetting_.factor != requestedSetting_.factor) {
        diagnostics_.rateCapClamps.fetch_add(1, std::memory_order_relaxed);
    }
    const int phaseMax = maxLatency_[static_cast<std::size_t>(choiceIndexOf(targetSetting_.phase))];
    targetLatency_ = std::clamp(requestedLatency_, latencyFor(targetSetting_), phaseMax);
    if (targetLatency_ != requestedLatency_) {
        diagnostics_.latencyClamps.fetch_add(1, std::memory_order_relaxed);
    }
}

void OversampledDevice::publishState() noexcept {
    diagnostics_.activeFactor.store(activeSetting_.factor, std::memory_order_relaxed);
    diagnostics_.activePhase.store(activeSetting_.phase, std::memory_order_relaxed);
    diagnostics_.targetFactor.store(targetSetting_.factor, std::memory_order_relaxed);
    diagnostics_.targetPhase.store(targetSetting_.phase, std::memory_order_relaxed);
    diagnostics_.reportedLatency.store(reportedLatency_, std::memory_order_relaxed);
}

void OversampledDevice::replayParameters(analog::DeviceProcessor &device) noexcept {
    for (std::size_t i = 0; i < parameterIds_.size(); ++i) {
        if (parameterSet_[i].load()) {
            device.setParameter(parameterIds_[i], parameterValues_[i].load());
        }
    }
}

// Plan "Switching": runs at a segment boundary while idle.
void OversampledDevice::beginPendingChange() noexcept {
    const int active = active_.load();
    const int target = indexOf(targetSetting_);
    if (target == active && targetLatency_ == reportedLatency_) {
        if (!(activeSetting_ == targetSetting_)) {
            activeSetting_ = targetSetting_; // a phase change on the shared 1x instance
            publishState();
        }
        return;
    }
    diagnostics_.switchCount.fetch_add(1, std::memory_order_relaxed);
    reportedLatency_ = targetLatency_;
    if (target == active) {
        // A reported-latency change on the same instance: the pad crossfades between its taps.
        activeSetting_ = targetSetting_;
        pads_[static_cast<std::size_t>(activePad_)].setDelay(targetLatency_ -
                                                             latencyFor(targetSetting_));
    } else {
        startIncoming();
        enterPhase(requestedKind_ == SwitchKind::Immediate   ? Phase::Idle
                   : requestedKind_ == SwitchKind::FadeOutIn ? Phase::FadeOut
                                                             : Phase::WarmUp);
    }
    publishState();
}

// Plan "Switching": cached parameters replayed, then reset(), so the instance starts settled at
// the current settings with no control glide. T07 finding: the warm-up also covers the
// instance's own settle time, so its slowest state mode has decayed by 120 dB at the fade.
void OversampledDevice::startIncoming() noexcept {
    const int target = indexOf(targetSetting_);
    incomingSetting_ = targetSetting_;
    incoming_.store(target);
    Instance &instance = instances_[static_cast<std::size_t>(target)];
    replayParameters(*instance.device);
    instance.device->reset();
    instance.oversampler.reset();
    LatencyPad &pad = pads_[static_cast<std::size_t>(1 - activePad_)];
    pad.setDelay(targetLatency_ - latencyFor(targetSetting_));
    pad.reset();
    incomingWarmupSamples_ =
        std::max(warmupSamples_, baseRateSettleSamples(*instance.device, targetSetting_.factor));
}

// Zero-length phases are skipped; reaching Idle completes the switch. FadeOutIn swaps the
// instances at the silent point between its fade-out and its fade-in.
void OversampledDevice::enterPhase(Phase phase) noexcept {
    if (phase == Phase::WarmUp) {
        if (incomingWarmupSamples_ > 0) {
            phase_ = Phase::WarmUp;
            phaseRemaining_ = incomingWarmupSamples_;
            return;
        }
        phase = Phase::Fade;
    }
    if (phase == Phase::Fade && fadeSamples_ > 0) {
        phase_ = Phase::Fade;
        phaseRemaining_ = fadeSamples_;
        return;
    }
    if (phase == Phase::FadeOut && fadeOutInSamples_ > 0) {
        phase_ = Phase::FadeOut;
        phaseRemaining_ = fadeOutInSamples_;
        return;
    }
    completeSwitch();
    if (phase == Phase::FadeIn && fadeOutInSamples_ > 0) {
        phase_ = Phase::FadeIn;
        phaseRemaining_ = fadeOutInSamples_;
    }
}

void OversampledDevice::completeSwitch() noexcept {
    active_.store(incoming_.load());
    activeSetting_ = incomingSetting_;
    incoming_.store(noInstance);
    activePad_ = 1 - activePad_;
    phase_ = Phase::Idle;
    phaseRemaining_ = 0;
    publishState();
}

void OversampledDevice::processSegment(float *const *io, int numChannels, int numSamples) noexcept {
    LatencyPad &activePad = pads_[static_cast<std::size_t>(activePad_)];
    if (phase_ == Phase::Idle) {
        runPath(active_.load(), activePad, io, io, numChannels, numSamples);
        return;
    }

    if (phase_ == Phase::FadeIn) {
        // The switch has completed; only the new path runs.
        runPath(active_.load(), activePad, io, io, numChannels, numSamples);
        applyFadeOutIn(io, numChannels, numSamples);
        finishSegment(numSamples);
        return;
    }

    // Both paths see the same input; the incoming one runs from a copy into its own buffer.
    std::array<float *, maxChannels> copy{};
    std::array<float *, maxChannels> incoming{};
    for (int channel = 0; channel < numChannels; ++channel) {
        const auto offset =
            static_cast<std::size_t>(channel) * static_cast<std::size_t>(maxBlockSize_);
        copy[static_cast<std::size_t>(channel)] = inputCopy_.data() + offset;
        incoming[static_cast<std::size_t>(channel)] = incomingOutput_.data() + offset;
        std::copy_n(io[channel], numSamples, copy[static_cast<std::size_t>(channel)]);
    }
    runPath(active_.load(), activePad, io, io, numChannels, numSamples);
    runPath(incoming_.load(), pads_[static_cast<std::size_t>(1 - activePad_)], copy.data(),
            incoming.data(), numChannels, numSamples);
    if (phase_ == Phase::Fade) {
        mixFade(io, numChannels, numSamples);
    } else if (phase_ == Phase::FadeOut) {
        applyFadeOutIn(io, numChannels, numSamples); // the incoming output is not heard yet
    }
    finishSegment(numSamples);
}

void OversampledDevice::finishSegment(int numSamples) noexcept {
    diagnostics_.samplesSwitching.fetch_add(static_cast<std::uint64_t>(numSamples),
                                            std::memory_order_relaxed);
    phaseRemaining_ -= numSamples;
    if (phaseRemaining_ == 0 && phase_ == Phase::FadeIn) {
        phase_ = Phase::Idle; // the switch completed when the fade-in began
    } else if (phaseRemaining_ == 0) {
        enterPhase(phase_ == Phase::WarmUp    ? Phase::Fade
                   : phase_ == Phase::FadeOut ? Phase::FadeIn
                                              : Phase::Idle);
    }
}

// Upsample -> device at N x -> downsample -> base-rate pad. in and out may be the same buffers.
// Above 1x, samples in `in` that are NaN or beyond maxInputMagnitude are overwritten with 0.
void OversampledDevice::runPath(int instanceIndex, LatencyPad &pad, float *const *in,
                                float *const *out, int numChannels, int numSamples) noexcept {
    Instance &instance = instances_[static_cast<std::size_t>(instanceIndex)];
    Oversampler &oversampler = instance.oversampler;
    // cpp-realtime-dsp NaN guard: a non-finite sample, or one large enough to overflow, would stay
    // in the halfband state forever. The input is checked separately because a device that outputs
    // 0 for it hides it from the output.
    // 1x has no state of its own and stays bit-identical to the bare device.
    const bool oversampled = oversampler.factor() != OversamplingFactor::x1;
    if (oversampled && zeroUnusableInput(in, numChannels, numSamples)) {
        ++guardResets_;
    }
    const std::span<float *const> high = oversampler.upsample(in, numChannels, numSamples);
    instance.device->process(high.data(), static_cast<int>(high.size()),
                             numSamples * factorValue(oversampler.factor()));
    oversampler.downsample(out, numChannels, numSamples);

    if (oversampled && !allFinite(out, numChannels, numSamples)) {
        oversampler.reset();
        for (int channel = 0; channel < numChannels; ++channel) {
            std::fill_n(out[channel], numSamples, 0.0f);
        }
        ++guardResets_;
    }
    pad.process(out, numChannels, numSamples);
}

// Equal-gain (linear) crossfade: both paths carry the same, correlated signal. The last fade
// sample has gain exactly 1 on the incoming path.
void OversampledDevice::mixFade(float *const *io, int numChannels, int numSamples) noexcept {
    const int position = fadeSamples_ - phaseRemaining_;
    const float length = static_cast<float>(fadeSamples_);
    for (int channel = 0; channel < numChannels; ++channel) {
        const float *const incoming =
            incomingOutput_.data() +
            static_cast<std::size_t>(channel) * static_cast<std::size_t>(maxBlockSize_);
        float *const output = io[channel];
        for (int i = 0; i < numSamples; ++i) {
            const float gain = static_cast<float>(position + i + 1) / length;
            output[i] = (1.0f - gain) * output[i] + gain * incoming[i];
        }
    }
}

// FadeOut: gain 1 - curve (ends at exactly 0); FadeIn: gain curve (ends at exactly 1). The two
// halves mirror each other, so the dip is symmetric and has no level bump.
void OversampledDevice::applyFadeOutIn(float *const *io, int numChannels, int numSamples) noexcept {
    const auto position = static_cast<std::size_t>(fadeOutInSamples_ - phaseRemaining_);
    const float *const curve = fadeOutInCurve_.data() + position;
    const bool fadingOut = phase_ == Phase::FadeOut;
    for (int channel = 0; channel < numChannels; ++channel) {
        float *const output = io[channel];
        for (int i = 0; i < numSamples; ++i) {
            const float gain = fadingOut ? 1.0f - curve[i] : curve[i];
            output[i] *= gain;
        }
    }
}

} // namespace analog::shared
