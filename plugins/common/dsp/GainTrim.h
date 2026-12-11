#pragma once

// extras-catalog, Input / output trim (x_in_trim, x_out_trim): smoothed linear gain, neutral at
// 0 dB. A gain change is a linear ramp of the linear gain over the smoothing time (no zipper).

#include <atomic>
#include <vector>

namespace analog::shared {

class GainTrim {
  public:
    static constexpr float kMinGainDb = -24.0f;
    static constexpr float kMaxGainDb = 24.0f;

    // Allocates. maxBlockSize >= 1; smoothingMs <= 0 makes every change a jump. Settles on the
    // current target (no ramp pending).
    void prepare(double sampleRate, int maxBlockSize, double smoothingMs = 20.0);
    // Lock-free, callable from any thread. Clamped to [-24, +24] dB; non-finite values are ignored.
    void setGainDb(float gainDb) noexcept;
    // Jumps to the target gain, no ramp.
    void reset() noexcept;

    // Any numSamples >= 0 (larger than maxBlockSize is processed in chunks). Settled at exactly
    // 0 dB the channels are left untouched (bit-identical).
    void process(float *const *channels, int numChannels, int numSamples) noexcept;

    // The gain applied to the most recent sample, in dB.
    [[nodiscard]] float currentGainDb() const noexcept;

  private:
    void startRampIfTargetChanged() noexcept;
    void fillRamp(int count) noexcept;

    std::atomic<float> targetDb_{0.0f};
    std::vector<float> rampGains_;
    int maxBlockSize_ = 1;
    int rampLength_ = 0;

    float appliedTargetDb_ = 0.0f;
    float targetGain_ = 1.0f;
    float currentGain_ = 1.0f;
    double rampStart_ = 0.0;
    int rampRemaining_ = 0;
};

} // namespace analog::shared
