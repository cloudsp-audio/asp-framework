#pragma once

#include <cstdint>
#include <string_view>

namespace analog {

// Interface every device in core/devices/ implements. Only prepare() may allocate;
// everything else runs on the audio thread.
class DeviceProcessor {
  public:
    virtual ~DeviceProcessor() = default;

    virtual void prepare(double sampleRate, int maxBlockSize, int numChannels) = 0;
    virtual void reset() noexcept = 0;
    virtual void process(float *const *io, int numChannels, int numSamples) noexcept = 0;

    // Values in real units (dB, Hz, ...). Returns false for unknown IDs.
    virtual bool setParameter(std::string_view id, double value) noexcept = 0;

    [[nodiscard]] virtual int getLatencySamples() const noexcept = 0;
    [[nodiscard]] virtual int getTailSamples() const noexcept = 0;

    // Samples at the prepared rate for a freshly reset instance to come within -120 dB
    // (relative) of one that has been running on the same input: the decay of its slowest
    // state mode. Wrappers that switch to a reset instance warm it up at least this long.
    // 0 = no state that outlasts the wrapper's own minimum warm-up.
    [[nodiscard]] virtual int getSettleSamples() const noexcept { return 0; }

    // Number of times a stage reset its state after a NaN/inf; read by tests.
    [[nodiscard]] virtual std::uint64_t getStageResetCount() const noexcept = 0;
};

} // namespace analog
