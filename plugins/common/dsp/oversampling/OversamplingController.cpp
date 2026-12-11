#include "dsp/oversampling/OversamplingController.h"

namespace analog::shared {

OversamplingSetting OversamplingController::wantedSetting(bool nonRealtime,
                                                          OversamplingFactor online,
                                                          OversamplingFactor offline,
                                                          OversamplingPhase phase) noexcept {
    return {nonRealtime ? offline : online, phase}; // D-039
}

void OversamplingController::prepare(double sampleRate, bool nonRealtime, OversamplingFactor online,
                                     OversamplingFactor offline, OversampledDevice &device) {
    prepare(sampleRate, nonRealtime, online, offline, OversamplingPhase::ZeroLatency, device);
}

void OversamplingController::beginBlock(bool nonRealtime, OversamplingFactor online,
                                        OversamplingFactor offline, int numSamples,
                                        OversampledDevice &device) noexcept {
    beginBlock(nonRealtime, online, offline, OversamplingPhase::ZeroLatency, numSamples, device);
}

void OversamplingController::prepare(double sampleRate, bool nonRealtime, OversamplingFactor online,
                                     OversamplingFactor offline, OversamplingPhase phase,
                                     OversampledDevice &device) {
    // Freeze the pass's seconds at the old rate, so a new rate cannot rescale them.
    passCarriedSeconds_ = passSeconds();
    passSamples_ = 0;
    sampleRate_ = sampleRate;
    mode_ = nonRealtime ? RenderMode::Offline : RenderMode::Online;
    online_ = online;
    offline_ = offline;
    phase_ = phase;

    // Plan T08 "prepare selects the instance directly": reset() completes the request at once.
    // D-046: the latency of the setting in use.
    const OversamplingSetting wanted = wantedSetting(nonRealtime, online, offline, phase);
    const int latency = device.latencyFor(wanted);
    device.setTarget(wanted, latency, SwitchKind::Immediate);
    device.reset();
    status_.linkDiagnostics(&device.diagnostics());

    if (!nonRealtime) {
        endOfflinePass();
    }
    publish(latency);
}

void OversamplingController::beginBlock(bool nonRealtime, OversamplingFactor online,
                                        OversamplingFactor offline, OversamplingPhase phase,
                                        int numSamples, OversampledDevice &device) noexcept {
    // The previous offline block ran (partly) at another factor if the device has not reached
    // the pass's factor by now: a crossfade was still fading the earlier factor out.
    // Plan shared/oversampling-phase-modes T02: only if that block ran samples; an Immediate
    // switch applies at the next non-empty process(), so an empty block leaves the old factor.
    if (passRunning_ && prevOfflineBlockRan_ && device.activeFactor() != passFactor_) {
        passFactorChanged_ = true;
    }

    const RenderMode mode = nonRealtime ? RenderMode::Offline : RenderMode::Online;
    const SwitchKind kind = mode != mode_ ? modeFlipKind_.load(std::memory_order_relaxed)
                                          : settingChangeKind_.load(std::memory_order_relaxed);
    mode_ = mode;
    online_ = online;
    offline_ = offline;
    phase_ = phase;

    // D-046: the latency of the setting in use.
    const OversamplingSetting wanted = wantedSetting(nonRealtime, online, offline, phase);
    const int latency = device.latencyFor(wanted);
    device.setTarget(wanted, latency, kind);

    if (nonRealtime) {
        trackOfflineBlock(numSamples, device.targetFactor());
    } else {
        endOfflinePass();
    }
    publish(latency);
}

void OversamplingController::setModeFlipKind(SwitchKind kind) noexcept {
    modeFlipKind_.store(kind, std::memory_order_relaxed);
}

void OversamplingController::setSettingChangeKind(SwitchKind kind) noexcept {
    settingChangeKind_.store(kind, std::memory_order_relaxed);
}

void OversamplingController::trackOfflineBlock(int numSamples,
                                               OversamplingFactor factorInUse) noexcept {
    if (!passRunning_) {
        passRunning_ = true;
        passSamples_ = 0;
        passCarriedSeconds_ = 0.0;
        passFactor_ = factorInUse;
        passFactorChanged_ = false;
        ++passCount_;
    } else if (factorInUse != passFactor_) {
        passFactorChanged_ = true;
        passFactor_ = factorInUse;
    }
    if (numSamples > 0) {
        passSamples_ += static_cast<std::uint64_t>(numSamples);
    }
    prevOfflineBlockRan_ = numSamples > 0;
}

void OversamplingController::endOfflinePass() noexcept {
    passRunning_ = false;
    prevOfflineBlockRan_ = false;
}

double OversamplingController::passSeconds() const noexcept {
    const double current =
        sampleRate_ > 0.0 ? static_cast<double>(passSamples_) / sampleRate_ : 0.0;
    return passCarriedSeconds_ + current;
}

void OversamplingController::publish(int reportedLatency) noexcept {
    status_.publishMode(mode_, online_, offline_, phase_, reportedLatency);
    status_.publishOfflinePass(passRunning_, passSeconds(), passFactor_, passFactorChanged_,
                               passCount_);
}

} // namespace analog::shared
