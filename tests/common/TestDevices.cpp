#include "common/TestDevices.h"

#include <algorithm>
#include <cstddef>

namespace analog_test {

float CubicNonlinearDevice::apply(float x) noexcept {
    const double v = x;
    return static_cast<float>(v + kSquareCoefficient * v * v + kCubeCoefficient * v * v * v);
}

void CubicNonlinearDevice::process(float *const *io, int numChannels, int numSamples) noexcept {
    for (int c = 0; c < numChannels; ++c)
        for (int i = 0; i < numSamples; ++i)
            io[c][i] = apply(io[c][i]);
}

PureDelayDevice::PureDelayDevice(int latencySamples) : latency_(std::max(latencySamples, 0)) {}

void PureDelayDevice::prepare(double, int, int numChannels) {
    numChannels_ = std::clamp(numChannels, 1, kMaxChannels);
    lines_.assign(static_cast<std::size_t>(numChannels_),
                  std::vector<float>(static_cast<std::size_t>(std::max(latency_, 1)), 0.0f));
    writePositions_.assign(static_cast<std::size_t>(numChannels_), 0);
}

void PureDelayDevice::reset() noexcept {
    for (auto &line : lines_)
        std::fill(line.begin(), line.end(), 0.0f);
    std::fill(writePositions_.begin(), writePositions_.end(), 0);
}

void PureDelayDevice::process(float *const *io, int numChannels, int numSamples) noexcept {
    if (latency_ == 0)
        return;
    const int channels = std::min(numChannels, numChannels_);
    for (int c = 0; c < channels; ++c) {
        auto &line = lines_[static_cast<std::size_t>(c)];
        int &position = writePositions_[static_cast<std::size_t>(c)];
        for (int i = 0; i < numSamples; ++i) {
            const float delayedSample = line[static_cast<std::size_t>(position)];
            line[static_cast<std::size_t>(position)] = io[c][i];
            io[c][i] = delayedSample;
            position = position + 1 == latency_ ? 0 : position + 1;
        }
    }
}

} // namespace analog_test
