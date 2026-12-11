#pragma once

// Plan shared/online-offline-oversampling, T08: turns (render mode, Online setting, Offline
// setting) into a factor and a latency for OversampledDevice every block, and keeps the
// lock-free OversamplingStatus for the UI.
// D-039: the Offline setting while the host reports non-real-time, the Online setting otherwise.
// D-046 (plan shared/oversampling-phase-modes T12): reported latency = latencyFor(setting in use),
// so it changes on a mode flip, a factor change of the mode in use, or a phase change; 0 at 1x.
// D-044: a mode flip uses the mode-flip kind (default Immediate); a setting or phase change uses
// the setting-change kind (default Crossfade). FadeOutIn avoids the comb of a crossfade between
// two latencies and the click of an Immediate cut.

#include "dsp/oversampling/OversampledDevice.h"
#include "dsp/oversampling/OversamplingFactor.h"
#include "dsp/oversampling/OversamplingStatus.h"

#include <atomic>
#include <cstdint>

namespace analog::shared {

class OversamplingController {
  public:
    // D-039: the setting the audio runs at for this mode.
    [[nodiscard]] static OversamplingSetting wantedSetting(bool nonRealtime,
                                                           OversamplingFactor online,
                                                           OversamplingFactor offline,
                                                           OversamplingPhase phase) noexcept;

    // Call after device.prepare() (latencyFor is only valid then), with no process() running.
    // Selects the instance directly: the device is reset onto the wanted setting, no switch.
    // An online nonRealtime ends a running offline pass; the last pass's values are kept.
    void prepare(double sampleRate, bool nonRealtime, OversamplingFactor online,
                 OversamplingFactor offline, OversamplingPhase phase, OversampledDevice &device);

    // Audio thread, once per block before device.process(), with the block's numSamples.
    // A pass starts at the first offline block and ends at the first online block.
    void beginBlock(bool nonRealtime, OversamplingFactor online, OversamplingFactor offline,
                    OversamplingPhase phase, int numSamples, OversampledDevice &device) noexcept;

    // ZeroLatency forms of the two calls above, until the plugin shell moves to the phase-mode
    // forms (plan T14).
    void prepare(double sampleRate, bool nonRealtime, OversamplingFactor online,
                 OversamplingFactor offline, OversampledDevice &device);
    void beginBlock(bool nonRealtime, OversamplingFactor online, OversamplingFactor offline,
                    int numSamples, OversampledDevice &device) noexcept;

    // Any thread; takes effect at the next mode flip. Default Immediate (D-044).
    void setModeFlipKind(SwitchKind kind) noexcept;
    // Any thread; takes effect at the next setting or phase change. Default Crossfade.
    void setSettingChangeKind(SwitchKind kind) noexcept;

    [[nodiscard]] const OversamplingStatus &status() const noexcept { return status_; }

  private:
    void trackOfflineBlock(int numSamples, OversamplingFactor factorInUse) noexcept;
    void endOfflinePass() noexcept;
    [[nodiscard]] double passSeconds() const noexcept;
    void publish(int reportedLatency) noexcept;

    std::atomic<SwitchKind> modeFlipKind_{SwitchKind::Immediate};
    std::atomic<SwitchKind> settingChangeKind_{SwitchKind::Crossfade};

    double sampleRate_ = 0.0;
    RenderMode mode_ = RenderMode::Online;
    OversamplingFactor online_ = OversamplingFactor::x1;
    OversamplingFactor offline_ = OversamplingFactor::x1;
    OversamplingPhase phase_ = OversamplingPhase::ZeroLatency;

    bool passRunning_ = false;
    std::uint64_t passSamples_ = 0;   // at sampleRate_
    double passCarriedSeconds_ = 0.0; // folded in by prepare(), which may change the rate
    OversamplingFactor passFactor_ = OversamplingFactor::x1;
    bool passFactorChanged_ = false;
    bool prevOfflineBlockRan_ = false; // the last offline beginBlock had numSamples > 0
    std::uint64_t passCount_ = 0;

    OversamplingStatus status_;
};

} // namespace analog::shared
