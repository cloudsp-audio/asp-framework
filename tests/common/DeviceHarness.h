#pragma once

#include "components/DeviceProcessor.h"
#include "signals/TestSignals.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace analog_test {

inline constexpr int kMaxChannels = 8;

using DeviceFactory = std::function<std::unique_ptr<analog::DeviceProcessor>()>;
using BlockSchedule = std::vector<int>;

struct DeviceUnderTest {
    DeviceFactory make;
    int numChannels = 2;
    int maxBlockSize = 2048;
    // From the device spec §5 "Channel differences"; enables the swap and mono checks.
    bool channelsSymmetric = true;
    // Largest |sample| allowed for silence in; 0 unless the device spec gives a noise floor.
    float silenceMaxAbs = 0.0f;
    // Only for a device whose contract is to output its input samples unchanged (a test
    // pass-through, or a wrapper required to be bit-identical to one). It must pass subnormal
    // input through, so "no subnormal output" does not apply; finiteness and resets still do.
    bool passesInputThrough = false;
};

BlockSchedule fixedSchedule(std::size_t length, int blockSize);
// Mix of empty, single-sample, odd and full-size blocks, from a fixed seed.
BlockSchedule randomSchedule(std::size_t length, int maxBlockSize, std::uint64_t seed);

std::unique_ptr<analog::DeviceProcessor> makePrepared(const DeviceUnderTest &dut, double sampleRate,
                                                      int numChannels);

// Steps a device through a copy of the input, in place, counting heap events inside process().
class BlockRenderer {
  public:
    BlockRenderer(analog::DeviceProcessor &device, Buffer input);

    void step(int numSamples);
    void run(const BlockSchedule &schedule);
    bool finished() const noexcept;
    std::size_t allocationEvents() const noexcept { return allocationEvents_; }
    const Buffer &output() const noexcept { return io_; }

  private:
    std::size_t remaining() const noexcept;

    analog::DeviceProcessor &device_;
    Buffer io_;
    std::size_t position_ = 0;
    std::size_t allocationEvents_ = 0;
};

Buffer render(analog::DeviceProcessor &device, const Buffer &input, const BlockSchedule &schedule);

// Sweep, noise, tone, gap and clicks with a seeded level offset (±3 dB) and start offset
// (dsp-metrics anti-gaming rule 2). Each channel gets different content.
Buffer programSignal(double sampleRate, int numChannels, std::uint64_t seed);

std::size_t lengthOf(const Buffer &buffer);
bool bitIdentical(const Buffer &a, const Buffer &b);
std::string describeDifference(const Buffer &a, const Buffer &b);
bool allFinite(const Buffer &buffer);
bool anySubnormal(const Buffer &buffer);
double maxAbs(const Buffer &buffer, std::size_t from = 0);
double maxAbsDifference(const Buffer &a, const Buffer &b, std::size_t from = 0);

// The dsp-metrics "Correctness and robustness" checks, one Catch2 SECTION each.
void runDeviceRobustness(const DeviceUnderTest &dut);

} // namespace analog_test
