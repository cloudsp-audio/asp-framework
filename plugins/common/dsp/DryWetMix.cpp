#include "dsp/DryWetMix.h"

#include "components/realtime/ScopedDenormalFlush.h"

#include <algorithm>
#include <cmath>

namespace analog::shared {

void DryWetMix::prepare(double sampleRate, int maxBlockSize, int maxChannels, double smoothingMs) {
    maxBlockSize_ = std::max(maxBlockSize, 1);
    maxChannels_ = std::max(maxChannels, 1);
    const double samples = std::max(smoothingMs, 0.0) * 0.001 * std::max(sampleRate, 0.0);
    rampLength_ = static_cast<int>(std::lround(std::min(samples, 1.0e9)));
    rampMix_.assign(static_cast<std::size_t>(maxBlockSize_), 1.0f);
    reset();
}

void DryWetMix::setMix(float mix01) noexcept {
    if (!std::isfinite(mix01)) {
        return;
    }
    targetMix_.store(std::clamp(mix01, 0.0f, 1.0f), std::memory_order_relaxed);
}

void DryWetMix::reset() noexcept {
    appliedTargetMix_ = targetMix_.load(std::memory_order_relaxed);
    currentMix_ = appliedTargetMix_;
    rampStart_ = 0.0;
    rampRemaining_ = 0;
}

void DryWetMix::process(const float *const *dry, float *const *wet, int numChannels,
                        int numSamples) noexcept {
    startRampIfTargetChanged();
    if (rampRemaining_ == 0 && currentMix_ == 1.0f) {
        return; // Fully wet: bit-identical.
    }
    const int channels = std::clamp(numChannels, 0, maxChannels_);
    const realtime::ScopedDenormalFlush denormalGuard;
    int offset = 0;
    while (offset < numSamples) {
        const int count = std::min(numSamples - offset, maxBlockSize_);
        if (rampRemaining_ == 0 && currentMix_ == 0.0f) {
            copyDry(dry, wet, channels, offset, count);
        } else if (rampRemaining_ > 0) {
            fillRamp(count);
            for (int channel = 0; channel < channels; ++channel) {
                const float *const drySamples = dry[channel] + offset;
                float *const wetSamples = wet[channel] + offset;
                for (int i = 0; i < count; ++i) {
                    const float mix = rampMix_[static_cast<std::size_t>(i)];
                    wetSamples[i] = (1.0f - mix) * drySamples[i] + mix * wetSamples[i];
                }
            }
        } else {
            const float mix = currentMix_;
            for (int channel = 0; channel < channels; ++channel) {
                const float *const drySamples = dry[channel] + offset;
                float *const wetSamples = wet[channel] + offset;
                for (int i = 0; i < count; ++i) {
                    wetSamples[i] = (1.0f - mix) * drySamples[i] + mix * wetSamples[i];
                }
            }
        }
        offset += count;
    }
}

// A new target restarts the ramp from the mix reached so far, so retargeting mid-ramp is smooth.
void DryWetMix::startRampIfTargetChanged() noexcept {
    const float requested = targetMix_.load(std::memory_order_relaxed);
    if (requested == appliedTargetMix_) {
        return;
    }
    appliedTargetMix_ = requested;
    if (rampLength_ <= 0) {
        currentMix_ = requested;
        rampRemaining_ = 0;
        return;
    }
    rampStart_ = currentMix_;
    rampRemaining_ = rampLength_;
}

// Per-sample mix values for the next count samples. Each is computed from the ramp position (no
// accumulated rounding), so the ramp stays monotonic and the last sample lands exactly on target.
// Once the ramp ends the rest of the segment holds the target.
void DryWetMix::fillRamp(int count) noexcept {
    const double span = static_cast<double>(appliedTargetMix_) - rampStart_;
    const double length = static_cast<double>(rampLength_);
    for (int i = 0; i < count; ++i) {
        if (rampRemaining_ > 1) {
            --rampRemaining_;
            const double position = static_cast<double>(rampLength_ - rampRemaining_) / length;
            currentMix_ = static_cast<float>(rampStart_ + span * position);
        } else if (rampRemaining_ == 1) {
            currentMix_ = appliedTargetMix_;
            rampRemaining_ = 0;
        }
        rampMix_[static_cast<std::size_t>(i)] = currentMix_;
    }
}

void DryWetMix::copyDry(const float *const *dry, float *const *wet, int numChannels, int offset,
                        int count) const noexcept {
    for (int channel = 0; channel < numChannels; ++channel) {
        const float *const source = dry[channel] + offset;
        float *const target = wet[channel] + offset;
        if (source != target) {
            std::copy(source, source + count, target);
        }
    }
}

} // namespace analog::shared
