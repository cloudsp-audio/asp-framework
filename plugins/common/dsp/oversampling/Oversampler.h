#pragma once

// Plan shared/online-offline-oversampling, T03: cascaded 2x halfband up/down conversion for one
// factor ("Filters" table), with the top-rate pad of the latency rule. Up to 2 channels.
// Plan shared/oversampling-phase-modes T06: either the HIIR chain (ZeroLatency) or the linear-phase
// FIR chain (LinearPhase, D-048).

#include "dsp/oversampling/OversamplingFactor.h"
#include "dsp/oversampling/OversamplingPhase.h"

#include <array>
#include <cstddef>
#include <memory>
#include <span>
#include <vector>

namespace analog::shared {

class Oversampler {
  public:
    static constexpr int maxChannels = 2;
    static constexpr int maxFactor = factorValue(maxOversamplingFactor);

    // Floats the shared scratch must hold: one maxBlockSize x N region per channel.
    [[nodiscard]] static constexpr std::size_t
    requiredScratchSize(OversamplingFactor factor, int maxBlockSize, int numChannels) noexcept {
        return static_cast<std::size_t>(maxBlockSize) *
               static_cast<std::size_t>(factorValue(factor)) *
               static_cast<std::size_t>(numChannels);
    }

    Oversampler();
    ~Oversampler();
    Oversampler(Oversampler &&) noexcept;
    Oversampler &operator=(Oversampler &&) noexcept;
    Oversampler(const Oversampler &) = delete;
    Oversampler &operator=(const Oversampler &) = delete;

    // Allocates. maxBlockSize is clamped to >= 1 and numChannels to 1..2. Throws
    // std::invalid_argument if the scratch is smaller than requiredScratchSize(). The scratch is
    // owned by the caller, must outlive this object's use, and may be shared by several
    // Oversamplers that run one after another.
    void prepare(OversamplingFactor factor, OversamplingPhase phase, int maxBlockSize,
                 int numChannels, int deviceLatencyAtFactorSamples,
                 std::span<float> sharedHighRateScratch);
    // ZeroLatency.
    void prepare(OversamplingFactor factor, int maxBlockSize, int numChannels,
                 int deviceLatencyAtFactorSamples, std::span<float> sharedHighRateScratch);
    void reset() noexcept;

    // Returns per-channel pointers into the scratch, numSamples x N each, for in-place processing.
    // numChannels and numSamples are clamped to the prepared sizes. 1x copies the input unchanged.
    std::span<float *const> upsample(const float *const *in, int numChannels,
                                     int numSamples) noexcept;
    // Top-rate pad, then the stages in reverse, from the scratch into out. Call once after each
    // upsample with the same numChannels and numSamples.
    void downsample(float *const *out, int numChannels, int numSamples) noexcept;

    [[nodiscard]] int latencySamples() const noexcept { return latency_; }
    [[nodiscard]] OversamplingFactor factor() const noexcept { return factor_; }
    [[nodiscard]] OversamplingPhase phase() const noexcept { return phase_; }

  private:
    struct ChannelFilters;
    struct LinearChannelFilters;

    [[nodiscard]] int clampChannels(int numChannels) const noexcept;
    [[nodiscard]] int clampSamples(int numSamples) const noexcept;
    void upsampleChannel(int channel, const float *in, int numSamples) noexcept;
    void applyTopRatePad(int channel, float *data, int count) noexcept;
    void downsampleChannel(int channel, float *out, int numSamples) noexcept;
    void upStage(int channel, int stage, float *out, const float *in, int inSamples) noexcept;
    void downStage(int channel, int stage, float *out, const float *in, int outSamples) noexcept;

    OversamplingFactor factor_ = OversamplingFactor::x1;
    OversamplingPhase phase_ = OversamplingPhase::ZeroLatency;
    int factorValue_ = 1;
    int stages_ = 0;
    int maxBlockSize_ = 0;
    int numChannels_ = 0;
    int topRatePad_ = 0;
    int latency_ = 0;
    std::vector<float> stageTemp_;
    std::array<std::array<float, maxFactor>, maxChannels> padState_{};
    std::array<std::unique_ptr<ChannelFilters>, maxChannels> filters_;
    std::array<std::unique_ptr<LinearChannelFilters>, maxChannels> linearFilters_;
    std::array<float *, maxChannels> channelPointers_{};
};

} // namespace analog::shared
