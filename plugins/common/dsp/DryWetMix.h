#pragma once

// extras-catalog, Mix (x_mix): linear-gain crossfade of latency-aligned dry and wet signals (they
// are correlated, so equal-power would bump the level). A mix change is a linear ramp over the
// smoothing time. Neutral is 1 (fully wet).

#include <atomic>
#include <vector>

namespace analog::shared {

class DryWetMix {
  public:
    // Allocates. maxBlockSize >= 1, maxChannels >= 1; smoothingMs <= 0 makes every change a jump.
    // Settles on the current target (no ramp pending).
    void prepare(double sampleRate, int maxBlockSize, int maxChannels, double smoothingMs = 20.0);
    // Lock-free, callable from any thread. 0 = dry, 1 = wet, clamped; non-finite values are
    // ignored.
    void setMix(float mix01) noexcept;
    // Jumps to the target mix, no ramp.
    void reset() noexcept;

    // Result written into wet. dry and wet may be the same buffers. Any numSamples >= 0 (larger
    // than maxBlockSize is processed in chunks); channels beyond maxChannels are left untouched.
    // Settled at 1: wet untouched (bit-identical). Settled at 0: wet becomes an exact copy of dry.
    void process(const float *const *dry, float *const *wet, int numChannels,
                 int numSamples) noexcept;
    // Same thread as process(): true if the next process() leaves wet untouched (reads no dry).
    [[nodiscard]] bool fullyWet() const noexcept {
        return targetMix_.load(std::memory_order_relaxed) == 1.0f && rampRemaining_ == 0 &&
               currentMix_ == 1.0f;
    }

  private:
    void startRampIfTargetChanged() noexcept;
    void fillRamp(int count) noexcept;
    void copyDry(const float *const *dry, float *const *wet, int numChannels, int offset,
                 int count) const noexcept;

    std::atomic<float> targetMix_{1.0f};
    std::vector<float> rampMix_;
    int maxBlockSize_ = 1;
    int maxChannels_ = 0;
    int rampLength_ = 0;

    float appliedTargetMix_ = 1.0f;
    float currentMix_ = 1.0f;
    double rampStart_ = 0.0;
    int rampRemaining_ = 0;
};

} // namespace analog::shared
