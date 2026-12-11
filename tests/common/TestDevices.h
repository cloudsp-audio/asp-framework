#pragma once

// Plan shared/online-offline-oversampling T04: minimal DeviceProcessors for testing wrappers and
// oversamplers. Each accepts any sample rate and block size, has no parameters, and never
// allocates outside prepare().

#include "components/DeviceProcessor.h"

#include <cstdint>
#include <string_view>
#include <vector>

namespace analog_test {

class IdentityDevice final : public analog::DeviceProcessor {
  public:
    void prepare(double, int, int) override {}
    void reset() noexcept override {}
    void process(float *const *, int, int) noexcept override {}
    bool setParameter(std::string_view, double) noexcept override { return false; }
    [[nodiscard]] int getLatencySamples() const noexcept override { return 0; }
    [[nodiscard]] int getTailSamples() const noexcept override { return 0; }
    [[nodiscard]] std::uint64_t getStageResetCount() const noexcept override { return 0; }
};

// y = x + a2 x^2 + a3 x^3. Degree 3 keeps every harmonic of a tone at or below 20 kHz under
// 3 x 20 kHz, so at 2x and above the curve itself never puts an alias inside 20 Hz-20 kHz: any
// in-band non-harmonic product after up -> curve -> down is a halfband image or alias leak.
class CubicNonlinearDevice final : public analog::DeviceProcessor {
  public:
    static constexpr double kSquareCoefficient = 0.125;
    static constexpr double kCubeCoefficient = -0.25;

    [[nodiscard]] static float apply(float x) noexcept;

    void prepare(double, int, int) override {}
    void reset() noexcept override {}
    void process(float *const *io, int numChannels, int numSamples) noexcept override;
    bool setParameter(std::string_view, double) noexcept override { return false; }
    [[nodiscard]] int getLatencySamples() const noexcept override { return 0; }
    [[nodiscard]] int getTailSamples() const noexcept override { return 0; }
    [[nodiscard]] std::uint64_t getStageResetCount() const noexcept override { return 0; }
};

// Delays every channel by a fixed number of samples at whatever rate it is prepared at, and
// reports that delay as its latency.
class PureDelayDevice final : public analog::DeviceProcessor {
  public:
    static constexpr int kMaxChannels = 8;

    explicit PureDelayDevice(int latencySamples);

    void prepare(double sampleRate, int maxBlockSize, int numChannels) override;
    void reset() noexcept override;
    void process(float *const *io, int numChannels, int numSamples) noexcept override;
    bool setParameter(std::string_view, double) noexcept override { return false; }
    [[nodiscard]] int getLatencySamples() const noexcept override { return latency_; }
    [[nodiscard]] int getTailSamples() const noexcept override { return latency_; }
    [[nodiscard]] std::uint64_t getStageResetCount() const noexcept override { return 0; }

  private:
    int latency_;
    int numChannels_ = 0;
    std::vector<std::vector<float>> lines_;
    std::vector<int> writePositions_;
};

} // namespace analog_test
