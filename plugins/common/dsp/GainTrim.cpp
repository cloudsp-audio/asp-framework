#include "dsp/GainTrim.h"

#include "components/realtime/ScopedDenormalFlush.h"

#include <algorithm>
#include <cmath>

namespace analog::shared {

namespace {

float dbToGain(float gainDb) noexcept {
    return gainDb == 0.0f ? 1.0f : static_cast<float>(std::pow(10.0, gainDb / 20.0));
}

} // namespace

void GainTrim::prepare(double sampleRate, int maxBlockSize, double smoothingMs) {
    maxBlockSize_ = std::max(maxBlockSize, 1);
    const double samples = std::max(smoothingMs, 0.0) * 0.001 * std::max(sampleRate, 0.0);
    rampLength_ = static_cast<int>(std::lround(std::min(samples, 1.0e9)));
    rampGains_.assign(static_cast<std::size_t>(maxBlockSize_), 1.0f);
    reset();
}

void GainTrim::setGainDb(float gainDb) noexcept {
    if (!std::isfinite(gainDb)) {
        return;
    }
    targetDb_.store(std::clamp(gainDb, kMinGainDb, kMaxGainDb), std::memory_order_relaxed);
}

void GainTrim::reset() noexcept {
    appliedTargetDb_ = targetDb_.load(std::memory_order_relaxed);
    targetGain_ = dbToGain(appliedTargetDb_);
    currentGain_ = targetGain_;
    rampStart_ = 0.0;
    rampRemaining_ = 0;
}

float GainTrim::currentGainDb() const noexcept {
    if (rampRemaining_ == 0) {
        return appliedTargetDb_;
    }
    return 20.0f * std::log10(currentGain_);
}

void GainTrim::process(float *const *channels, int numChannels, int numSamples) noexcept {
    startRampIfTargetChanged();
    if (rampRemaining_ == 0 && targetGain_ == 1.0f) {
        return; // Neutral: bit-identical pass-through.
    }
    const realtime::ScopedDenormalFlush denormalGuard;
    int offset = 0;
    while (offset < numSamples) {
        const int count = std::min(numSamples - offset, maxBlockSize_);
        if (rampRemaining_ > 0 && !rampGains_.empty()) {
            fillRamp(count);
            for (int channel = 0; channel < numChannels; ++channel) {
                float *const samples = channels[channel] + offset;
                for (int i = 0; i < count; ++i) {
                    samples[i] *= rampGains_[static_cast<std::size_t>(i)];
                }
            }
        } else {
            for (int channel = 0; channel < numChannels; ++channel) {
                float *const samples = channels[channel] + offset;
                for (int i = 0; i < count; ++i) {
                    samples[i] *= targetGain_;
                }
            }
        }
        offset += count;
    }
}

// A new target restarts the ramp from the gain reached so far, so retargeting mid-ramp is smooth.
void GainTrim::startRampIfTargetChanged() noexcept {
    const float requestedDb = targetDb_.load(std::memory_order_relaxed);
    if (requestedDb == appliedTargetDb_) {
        return;
    }
    appliedTargetDb_ = requestedDb;
    targetGain_ = dbToGain(requestedDb);
    if (rampLength_ <= 0) {
        currentGain_ = targetGain_;
        rampRemaining_ = 0;
        return;
    }
    rampStart_ = currentGain_;
    rampRemaining_ = rampLength_;
}

// Per-sample gains for the next count samples. Each is computed from the ramp position (no
// accumulated rounding), so the ramp stays monotonic and the last sample lands exactly on target.
void GainTrim::fillRamp(int count) noexcept {
    const double span = static_cast<double>(targetGain_) - rampStart_;
    const double length = static_cast<double>(rampLength_);
    for (int i = 0; i < count; ++i) {
        if (rampRemaining_ > 1) {
            --rampRemaining_;
            const double position = static_cast<double>(rampLength_ - rampRemaining_) / length;
            currentGain_ = static_cast<float>(rampStart_ + span * position);
        } else if (rampRemaining_ == 1) {
            currentGain_ = targetGain_;
            rampRemaining_ = 0;
        }
        rampGains_[static_cast<std::size_t>(i)] = currentGain_;
    }
}

} // namespace analog::shared
