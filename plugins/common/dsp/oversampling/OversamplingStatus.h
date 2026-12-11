#pragma once

// Plan shared/online-offline-oversampling, T08: lock-free status of the Online/Offline mode
// controller for the UI (D-039, D-046), including the last offline pass. One writer (the
// controller, on the audio thread or in prepare), any number of readers on any thread. Every
// field is stored and loaded relaxed, so a reader may see fields from neighbouring blocks.

#include "dsp/oversampling/OversamplingDiagnostics.h"
#include "dsp/oversampling/OversamplingFactor.h"
#include "dsp/oversampling/OversamplingPhase.h"

#include <atomic>
#include <cstdint>

namespace analog::shared {

enum class RenderMode { Online, Offline };

struct OversamplingStatusSnapshot {
    RenderMode detectedMode = RenderMode::Online;
    OversamplingFactor onlineSetting = OversamplingFactor::x1;
    OversamplingFactor offlineSetting = OversamplingFactor::x1;
    // Plan shared/oversampling-phase-modes T12: the x_os_phase setting (D-047), both modes.
    OversamplingPhase phase = OversamplingPhase::ZeroLatency;
    // Live from the wrapped device: the factor the audio is running at now.
    OversamplingFactor activeFactor = OversamplingFactor::x1;
    // D-046: the latency of the setting in use, latencyFor({factor of the detected mode, phase});
    // 0 at 1x.
    int reportedLatency = 0;
    // While true, the lastOfflinePass* fields describe the pass still running.
    bool offlinePassRunning = false;
    double lastOfflinePassSeconds = 0.0;
    // The factor in use at the pass's last block (after any internal-rate cap).
    OversamplingFactor lastOfflinePassFactor = OversamplingFactor::x1;
    // Part of the pass ran at another factor: a setting changed during it, or a crossfade
    // mode flip (or a running switch) was still fading in the earlier factor.
    bool lastOfflinePassFactorChanged = false;
    // Passes started since construction (the running one included).
    std::uint64_t offlinePassCount = 0;
    // Live from the wrapped device's diagnostics.
    std::uint64_t switchCount = 0;
};

class OversamplingStatus {
  public:
    // Any thread. The device linked with linkDiagnostics() must outlive every read().
    [[nodiscard]] OversamplingStatusSnapshot read() const noexcept {
        constexpr auto relaxed = std::memory_order_relaxed;
        OversamplingStatusSnapshot snapshot;
        snapshot.detectedMode = detectedMode_.load(relaxed);
        snapshot.onlineSetting = onlineSetting_.load(relaxed);
        snapshot.offlineSetting = offlineSetting_.load(relaxed);
        snapshot.phase = phase_.load(relaxed);
        snapshot.reportedLatency = reportedLatency_.load(relaxed);
        snapshot.offlinePassRunning = offlinePassRunning_.load(relaxed);
        snapshot.lastOfflinePassSeconds = lastOfflinePassSeconds_.load(relaxed);
        snapshot.lastOfflinePassFactor = lastOfflinePassFactor_.load(relaxed);
        snapshot.lastOfflinePassFactorChanged = lastOfflinePassFactorChanged_.load(relaxed);
        snapshot.offlinePassCount = offlinePassCount_.load(relaxed);
        if (const OversamplingDiagnostics *const diagnostics = diagnostics_.load(relaxed)) {
            snapshot.activeFactor = diagnostics->activeFactor.load(relaxed);
            snapshot.switchCount = diagnostics->switchCount.load(relaxed);
        }
        return snapshot;
    }

    // Writer side: OversamplingController only (single writer).
    void linkDiagnostics(const OversamplingDiagnostics *diagnostics) noexcept {
        diagnostics_.store(diagnostics, std::memory_order_relaxed);
    }

    void publishMode(RenderMode mode, OversamplingFactor online, OversamplingFactor offline,
                     OversamplingPhase phase, int reportedLatency) noexcept {
        constexpr auto relaxed = std::memory_order_relaxed;
        detectedMode_.store(mode, relaxed);
        onlineSetting_.store(online, relaxed);
        offlineSetting_.store(offline, relaxed);
        phase_.store(phase, relaxed);
        reportedLatency_.store(reportedLatency, relaxed);
    }

    void publishOfflinePass(bool running, double seconds, OversamplingFactor factor,
                            bool factorChanged, std::uint64_t count) noexcept {
        constexpr auto relaxed = std::memory_order_relaxed;
        offlinePassRunning_.store(running, relaxed);
        lastOfflinePassSeconds_.store(seconds, relaxed);
        lastOfflinePassFactor_.store(factor, relaxed);
        lastOfflinePassFactorChanged_.store(factorChanged, relaxed);
        offlinePassCount_.store(count, relaxed);
    }

  private:
    // "Readable from the message thread without locks" holds only if these never fall back to a
    // lock-based atomic.
    static_assert(std::atomic<double>::is_always_lock_free);
    static_assert(std::atomic<std::uint64_t>::is_always_lock_free);

    std::atomic<RenderMode> detectedMode_{RenderMode::Online};
    std::atomic<OversamplingFactor> onlineSetting_{OversamplingFactor::x1};
    std::atomic<OversamplingFactor> offlineSetting_{OversamplingFactor::x1};
    std::atomic<OversamplingPhase> phase_{OversamplingPhase::ZeroLatency};
    std::atomic<int> reportedLatency_{0};
    std::atomic<bool> offlinePassRunning_{false};
    std::atomic<double> lastOfflinePassSeconds_{0.0};
    std::atomic<OversamplingFactor> lastOfflinePassFactor_{OversamplingFactor::x1};
    std::atomic<bool> lastOfflinePassFactorChanged_{false};
    std::atomic<std::uint64_t> offlinePassCount_{0};
    std::atomic<const OversamplingDiagnostics *> diagnostics_{nullptr};
};

} // namespace analog::shared
