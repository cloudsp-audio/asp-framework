#pragma once

// Plan shared/online-offline-oversampling, T06: lock-free diagnostics of OversampledDevice. One
// writer (the audio thread), any number of readers; every field is read and written relaxed, so
// a reader may see fields from neighbouring blocks.

#include "dsp/oversampling/OversamplingFactor.h"
#include "dsp/oversampling/OversamplingPhase.h"

#include <atomic>
#include <cstdint>

namespace analog::shared {

struct OversamplingDiagnostics {
    std::atomic<OversamplingFactor> activeFactor{OversamplingFactor::x1};
    // Plan shared/oversampling-phase-modes T10: the phase mode of the setting in use.
    std::atomic<OversamplingPhase> activePhase{OversamplingPhase::ZeroLatency};
    // The factor being switched to, after any internal-rate cap.
    std::atomic<OversamplingFactor> targetFactor{OversamplingFactor::x1};
    std::atomic<OversamplingPhase> targetPhase{OversamplingPhase::ZeroLatency};
    std::atomic<int> reportedLatency{0};
    // Applied target changes: instance switches (factor or phase) and same-instance latency
    // changes.
    std::atomic<std::uint64_t> switchCount{0};
    // setTarget() changes that arrived while a factor switch was running.
    std::atomic<std::uint64_t> retargetsDuringSwitch{0};
    // Requested latencies moved into latencyFor(setting)..the largest latency of its phase.
    std::atomic<std::uint64_t> latencyClamps{0};
    // Requested factors lowered by OversampledDeviceConfig::maxInternalRate.
    std::atomic<std::uint64_t> rateCapClamps{0};
    // Base-rate samples processed during warm-up and crossfade.
    std::atomic<std::uint64_t> samplesSwitching{0};
};

} // namespace analog::shared
