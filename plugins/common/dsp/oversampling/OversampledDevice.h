#pragma once

// Plan shared/online-offline-oversampling, T06: runs any DeviceProcessor at 1x up to the highest
// factor ("Switching: one pre-prepared instance per factor", option A), pads the path in use up to
// the reported latency (D-041), and switches factor or latency without allocation: warm-up then an
// equal-gain crossfade, or an instant switch (D-044), or a short fade-out / fade-in (SwitchKind
// FadeOutIn). Plan shared/oversampling-phase-modes T10: one instance per (factor, phase) setting,
// 1x shared; a phase change switches like a factor change; latency per setting
// (D-046).

#include "components/DeviceProcessor.h"
#include "dsp/LatencyPad.h"
#include "dsp/oversampling/Oversampler.h"
#include "dsp/oversampling/OversamplingDiagnostics.h"
#include "dsp/oversampling/OversamplingFactor.h"
#include "dsp/oversampling/OversamplingPhase.h"

#include <array>
#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace analog::shared {

// FadeOutIn: the old path fades out while the freshly reset new one runs unheard, the instances
// swap at silence, the new path fades in (raised-cosine halves). Two latencies never mix, so no
// comb and no level bump; the dip lasts 2 x switchFadeOutInSeconds.
enum class SwitchKind { Crossfade, Immediate, FadeOutIn };

struct OversampledDeviceConfig {
    // Minimum; a Crossfade switch warms up for at least the incoming device's settle time.
    double switchWarmupSeconds = 0.1;
    double switchFadeSeconds = 0.03;
    double switchFadeOutInSeconds = 0.005; // each half of a FadeOutIn switch
    double maxInternalRate = 0.0;          // Hz; 0 = no cap (D-045)
};

class OversampledDevice final : public analog::DeviceProcessor {
  public:
    using Factory = std::function<std::unique_ptr<analog::DeviceProcessor>()>;

    static constexpr int maxChannels = Oversampler::maxChannels;

    // Calls makeDevice once per distinct setting up to maxOversamplingFactor (1x is shared
    // by both phases), here only. A factor above the highest is treated as the highest.
    // Throws std::invalid_argument if makeDevice is empty or returns null. parameterIds are copied.
    OversampledDevice(const Factory &makeDevice, std::span<const std::string_view> parameterIds,
                      OversampledDeviceConfig config = {});
    ~OversampledDevice() override;
    OversampledDevice(const OversampledDevice &) = delete;
    OversampledDevice &operator=(const OversampledDevice &) = delete;

    // Allocates. Prepares every instance at sampleRate x N with maxBlockSize x N. numChannels is
    // clamped to 1..2. Starts directly on the current target (no switch).
    void prepare(double sampleRate, int maxBlockSize, int numChannels) override;
    // Finishes any switch at once: the target becomes active and all paths are cleared.
    void reset() noexcept override;
    // Any numSamples >= 0 (above maxBlockSize is processed in chunks).
    void process(float *const *io, int numChannels, int numSamples) noexcept override;
    // Cached for every ID given at construction, then forwarded to the active instance (and the
    // incoming one during a switch); returns the active instance's result. A switched-in instance
    // gets the whole cache replayed. Memory-safe from any thread, but only calls made on the
    // audio thread are ordered exactly with a switch.
    bool setParameter(std::string_view id, double value) noexcept override;

    // Current reported latency; safe from any thread.
    [[nodiscard]] int getLatencySamples() const noexcept override;
    // Reported latency + the active instance's tail / N, rounded up, + the halfbands' own
    // ring-down to exact zero (ZeroLatency: 2955 base-rate samples at 2x, 3229 at 4x and up;
    // LinearPhase: the FIR cascade's half length, 87..100; 0 at 1x).
    [[nodiscard]] int getTailSamples() const noexcept override;
    // Sum over the instances, plus this wrapper's own resets of a halfband path after a
    // non-finite output and its repairs of non-finite or absurdly large
    // input (one per path and block).
    [[nodiscard]] std::uint64_t getStageResetCount() const noexcept override;

    // Audio thread, or before prepare(). No-op if setting and latency equal the last request.
    // reportedLatency is clamped to latencyFor(setting)..the largest latency of the setting's
    // phase (counted). A switch between settings with different latencies crossfades the old
    // path (old latency) into the new one (new latency); getLatencySamples() returns the new
    // latency from the switch start (D-046).
    // Crossfade: a request made during a switch waits for it to finish (latest wins, counted).
    // Immediate: cancels a running switch and switches at the next process() to a freshly
    // reset instance; on the active instance only the latency changes, through the pad's fade.
    // A phase change at 1x keeps the shared 1x instance: no switch.
    void setTarget(OversamplingSetting setting, int reportedLatency, SwitchKind kind) noexcept;
    // ZeroLatency.
    void setTarget(OversamplingFactor factor, int reportedLatency, SwitchKind kind) noexcept;

    [[nodiscard]] OversamplingSetting activeSetting() const noexcept;
    [[nodiscard]] OversamplingSetting targetSetting() const noexcept;
    [[nodiscard]] OversamplingFactor activeFactor() const noexcept;
    [[nodiscard]] OversamplingFactor targetFactor() const noexcept;

    // Valid after prepare(); safe from any thread. With maxInternalRate set, a capped factor
    // reports the latency of the factor it falls back to (same phase).
    [[nodiscard]] int latencyFor(OversamplingSetting setting) const noexcept;
    // ZeroLatency.
    [[nodiscard]] int latencyFor(OversamplingFactor factor) const noexcept;
    // ZeroLatency; D-041 rule, kept for callers that still pad to the larger factor.
    [[nodiscard]] int latencyForPair(OversamplingFactor a, OversamplingFactor b) const noexcept;

    [[nodiscard]] const OversamplingDiagnostics &diagnostics() const noexcept {
        return diagnostics_;
    }

  private:
    static constexpr int factorCount = static_cast<int>(allOversamplingFactors.size());
    static constexpr int phaseCount = static_cast<int>(allOversamplingPhases.size());
    static constexpr int settingCount = 1 + (factorCount - 1) * phaseCount;
    static constexpr int noInstance = -1;

    enum class Phase { Idle, WarmUp, Fade, FadeOut, FadeIn };

    struct Instance {
        std::unique_ptr<analog::DeviceProcessor> device;
        Oversampler oversampler;
    };

    [[nodiscard]] OversamplingFactor cappedFactor(OversamplingFactor factor) const noexcept;
    [[nodiscard]] OversamplingSetting cappedSetting(OversamplingSetting setting) const noexcept;
    void resolveTarget() noexcept;
    void publishState() noexcept;
    void replayParameters(analog::DeviceProcessor &device) noexcept;

    void beginPendingChange() noexcept;
    void startIncoming() noexcept;
    void enterPhase(Phase phase) noexcept;
    void completeSwitch() noexcept;

    void processSegment(float *const *io, int numChannels, int numSamples) noexcept;
    void runPath(int instance, LatencyPad &pad, float *const *in, float *const *out,
                 int numChannels, int numSamples) noexcept;
    void mixFade(float *const *io, int numChannels, int numSamples) noexcept;
    void applyFadeOutIn(float *const *io, int numChannels, int numSamples) noexcept;
    void finishSegment(int numSamples) noexcept;

    OversampledDeviceConfig config_;
    std::array<Instance, settingCount> instances_;
    std::vector<std::string> parameterIds_;
    std::vector<std::atomic<double>> parameterValues_;
    std::vector<std::atomic<bool>> parameterSet_;

    std::vector<float> scratch_;
    std::vector<float> inputCopy_;
    std::vector<float> incomingOutput_;
    std::vector<float> fadeOutInCurve_; // rising raised-cosine half; last value exactly 1
    std::array<LatencyPad, 2> pads_;
    std::array<std::atomic<int>, settingCount> latencies_{}; // by requested setting
    std::array<int, settingCount> ringSamples_{};            // by instance
    std::array<int, phaseCount> maxLatency_{};

    double sampleRate_ = 0.0;
    int maxBlockSize_ = 0;
    int numChannels_ = 0;
    int warmupSamples_ = 0; // floor: configured warm-up and the largest pad delay
    int incomingWarmupSamples_ = 0;
    int fadeSamples_ = 0;
    int fadeOutInSamples_ = 0;
    bool prepared_ = false;

    OversamplingSetting requestedSetting_;
    int requestedLatency_ = 0;
    SwitchKind requestedKind_ = SwitchKind::Crossfade;
    OversamplingSetting targetSetting_; // after the rate cap
    int targetLatency_ = 0;
    OversamplingSetting activeSetting_;   // audio thread
    OversamplingSetting incomingSetting_; // audio thread, during a switch

    std::atomic<int> active_{0};
    std::atomic<int> incoming_{noInstance};
    int activePad_ = 0;
    int reportedLatency_ = 0;
    Phase phase_ = Phase::Idle;
    int phaseRemaining_ = 0;
    std::uint64_t guardResets_ = 0;

    OversamplingDiagnostics diagnostics_;
};

} // namespace analog::shared
