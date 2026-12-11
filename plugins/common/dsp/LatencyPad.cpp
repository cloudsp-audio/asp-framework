#include "dsp/LatencyPad.h"

#include <algorithm>
#include <bit>

namespace analog::shared {

void LatencyPad::prepare(int maxDelaySamples, int maxBlockSize, int numChannels,
                         int changeFadeSamples) {
    maxDelay_ = std::max(maxDelaySamples, 0);
    maxBlockSize_ = std::max(maxBlockSize, 1);
    numChannels_ = std::max(numChannels, 1);
    fadeLength_ = std::max(changeFadeSamples, 0);

    // A segment of up to maxBlockSize is written before it is read, so the ring must hold that
    // segment plus the longest tap behind it.
    ringSize_ = std::bit_ceil(static_cast<std::size_t>(maxDelay_) +
                              static_cast<std::size_t>(maxBlockSize_));
    ringMask_ = ringSize_ - 1;
    rings_.assign(ringSize_ * static_cast<std::size_t>(numChannels_), 0.0f);

    requestedDelay_ = std::clamp(requestedDelay_, 0, maxDelay_);
    reset();
}

void LatencyPad::reset() noexcept {
    std::fill(rings_.begin(), rings_.end(), 0.0f);
    writePos_ = 0;
    tapDelay_ = requestedDelay_;
    fadeToDelay_ = requestedDelay_;
    fadePosition_ = 0;
    fadeRemaining_ = 0;
}

void LatencyPad::setDelay(int samples) noexcept {
    requestedDelay_ = std::clamp(samples, 0, maxDelay_);
}

// Segments end where a fade ends, so a waiting request starts on the same sample whatever the
// block split (block-size invariance).
void LatencyPad::process(float *const *io, int numChannels, int numSamples) noexcept {
    if (rings_.empty()) {
        return;
    }
    const int channels = std::clamp(numChannels, 0, numChannels_);
    int offset = 0;
    while (offset < numSamples) {
        if (fadeRemaining_ == 0 && requestedDelay_ != tapDelay_) {
            beginPendingChange();
        }
        const bool fading = fadeRemaining_ > 0;
        int count = std::min(numSamples - offset, maxBlockSize_);
        if (fading) {
            count = std::min(count, fadeRemaining_);
        }

        writeSegment(io, channels, offset, count);
        if (fading) {
            readFade(io, channels, offset, count);
            fadePosition_ += count;
            fadeRemaining_ -= count;
            if (fadeRemaining_ == 0) {
                tapDelay_ = fadeToDelay_;
            }
        } else {
            readSteady(io, channels, offset, count);
        }
        writePos_ = (writePos_ + static_cast<std::size_t>(count)) & ringMask_;
        offset += count;
    }
}

void LatencyPad::beginPendingChange() noexcept {
    if (fadeLength_ == 0) {
        tapDelay_ = requestedDelay_;
        return;
    }
    fadeToDelay_ = requestedDelay_;
    fadePosition_ = 0;
    fadeRemaining_ = fadeLength_;
}

void LatencyPad::writeSegment(float *const *io, int numChannels, int offset, int count) noexcept {
    for (int channel = 0; channel < numChannels_; ++channel) {
        float *const history = ring(channel);
        const float *const input = channel < numChannels ? io[channel] + offset : nullptr;
        for (int i = 0; i < count; ++i) {
            history[tapIndex(i, 0)] = input != nullptr ? input[i] : 0.0f;
        }
    }
}

void LatencyPad::readSteady(float *const *io, int numChannels, int offset, int count) noexcept {
    if (tapDelay_ == 0) {
        return; // io already holds the segment unchanged.
    }
    for (int channel = 0; channel < numChannels; ++channel) {
        const float *const history = ring(channel);
        float *const output = io[channel] + offset;
        for (int i = 0; i < count; ++i) {
            output[i] = history[tapIndex(i, tapDelay_)];
        }
    }
}

// Equal-gain (linear) crossfade: the two taps carry the same, correlated signal. The last fade
// sample has gain exactly 1 on the new tap.
void LatencyPad::readFade(float *const *io, int numChannels, int offset, int count) noexcept {
    const float length = static_cast<float>(fadeLength_);
    for (int channel = 0; channel < numChannels; ++channel) {
        const float *const history = ring(channel);
        float *const output = io[channel] + offset;
        for (int i = 0; i < count; ++i) {
            const float gain = static_cast<float>(fadePosition_ + i + 1) / length;
            const float oldTap = history[tapIndex(i, tapDelay_)];
            const float newTap = history[tapIndex(i, fadeToDelay_)];
            output[i] = (1.0f - gain) * oldTap + gain * newTap;
        }
    }
}

float *LatencyPad::ring(int channel) noexcept {
    return rings_.data() + ringSize_ * static_cast<std::size_t>(channel);
}

// Ring index of segment sample i, delaySamples back (delaySamples <= maxDelay_ < ringSize_).
std::size_t LatencyPad::tapIndex(int i, int delaySamples) const noexcept {
    return (writePos_ + static_cast<std::size_t>(i) + ringSize_ -
            static_cast<std::size_t>(delaySamples)) &
           ringMask_;
}

} // namespace analog::shared
