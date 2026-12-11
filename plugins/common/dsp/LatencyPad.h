#pragma once

// Plan shared/online-offline-oversampling, T05: multichannel integer delay used to pad the shorter
// oversampling path and the shell's dry/bypass path (extras-catalog Bypass row: latency-matched
// dry path). A delay change is an equal-gain crossfade from the old tap to the new tap.

#include <cstddef>
#include <vector>

namespace analog::shared {

class LatencyPad {
  public:
    // Allocates. Negative sizes are clamped: maxDelaySamples >= 0, maxBlockSize >= 1,
    // numChannels >= 1, changeFadeSamples >= 0 (0 = a delay change is a hard switch). The
    // requested delay is kept, clamped to the new maximum, and the state is cleared.
    void prepare(int maxDelaySamples, int maxBlockSize, int numChannels, int changeFadeSamples);
    // Clears the history and applies the requested delay at once (no fade pending).
    void reset() noexcept;

    // Clamped to 0..maxDelaySamples. Takes effect at the next process(). A request made while a
    // fade runs waits for that fade to end, then fades on from there (latest request wins).
    void setDelay(int samples) noexcept;
    // The latest requested delay; the output reaches it once any pending fades have finished.
    [[nodiscard]] int delay() const noexcept { return requestedDelay_; }

    // Any numSamples >= 0 (larger than maxBlockSize is processed in chunks). Prepared channels
    // beyond numChannels are fed silence so every channel stays aligned. Delay 0 with no change
    // pending is bit-identical to the input.
    void process(float *const *io, int numChannels, int numSamples) noexcept;

  private:
    void beginPendingChange() noexcept;
    void writeSegment(float *const *io, int numChannels, int offset, int count) noexcept;
    void readSteady(float *const *io, int numChannels, int offset, int count) noexcept;
    void readFade(float *const *io, int numChannels, int offset, int count) noexcept;
    [[nodiscard]] float *ring(int channel) noexcept;
    [[nodiscard]] std::size_t tapIndex(int i, int delaySamples) const noexcept;

    std::vector<float> rings_;
    std::size_t ringSize_ = 1;
    std::size_t ringMask_ = 0;
    std::size_t writePos_ = 0;
    int maxDelay_ = 0;
    int maxBlockSize_ = 1;
    int numChannels_ = 0;
    int fadeLength_ = 0;

    int requestedDelay_ = 0;
    int tapDelay_ = 0;
    int fadeToDelay_ = 0;
    int fadePosition_ = 0;
    int fadeRemaining_ = 0;
};

} // namespace analog::shared
