#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <limits>
#include <numbers>
#include <vector>

namespace analog_test {

using Channel = std::vector<float>;
using Buffer = std::vector<Channel>;

inline constexpr double kSampleRates[] = {44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0};

// SplitMix64. Fully specified, so every compiler and platform generates the same signals
// (std:: distributions are implementation-defined).
class Rng {
  public:
    explicit Rng(std::uint64_t seed) noexcept : state_(seed) {}

    std::uint64_t next() noexcept {
        std::uint64_t z = (state_ += 0x9E3779B97F4A7C15ull);
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
        return z ^ (z >> 31);
    }

    double uniform() noexcept { return static_cast<double>(next() >> 11) * 0x1.0p-53; }

    double uniform(double lo, double hi) noexcept { return lo + (hi - lo) * uniform(); }

    int uniformInt(int lo, int hi) noexcept {
        const auto span = static_cast<std::uint64_t>(static_cast<std::int64_t>(hi) - lo) + 1u;
        return lo + static_cast<int>(next() % span);
    }

  private:
    std::uint64_t state_;
};

inline double dbToGain(double db) { return std::pow(10.0, db / 20.0); }

inline double gainToDb(double gain) { return 20.0 * std::log10(gain); }

inline std::size_t samplesFor(double sampleRate, double seconds) {
    return static_cast<std::size_t>(std::llround(sampleRate * seconds));
}

inline Channel sine(double sampleRate, std::size_t length, double freqHz, double amplitude,
                    double phase = 0.0) {
    Channel out(length);
    const double step = 2.0 * std::numbers::pi * freqHz / sampleRate;
    for (std::size_t i = 0; i < length; ++i)
        out[i] = static_cast<float>(amplitude * std::sin(step * static_cast<double>(i) + phase));
    return out;
}

// Exponential sweep; f1 is capped below Nyquist so the sweep stays band-limited at every rate.
inline Channel logSweep(double sampleRate, std::size_t length, double f0, double f1,
                        double amplitude) {
    f1 = std::min(f1, 0.45 * sampleRate);
    const double duration = static_cast<double>(length) / sampleRate;
    const double logRatio = std::log(f1 / f0);
    Channel out(length);
    for (std::size_t i = 0; i < length; ++i) {
        const double t = static_cast<double>(i) / sampleRate;
        const double phase = 2.0 * std::numbers::pi * f0 * duration / logRatio *
                             (std::exp(t * logRatio / duration) - 1.0);
        out[i] = static_cast<float>(amplitude * std::sin(phase));
    }
    return out;
}

inline Channel square(double sampleRate, std::size_t length, double freqHz, double amplitude) {
    Channel out(length);
    for (std::size_t i = 0; i < length; ++i) {
        const double cycle = std::fmod(static_cast<double>(i) * freqHz / sampleRate, 1.0);
        out[i] = static_cast<float>(cycle < 0.5 ? amplitude : -amplitude);
    }
    return out;
}

inline Channel whiteNoise(Rng &rng, std::size_t length, double amplitude) {
    Channel out(length);
    for (float &sample : out)
        sample = static_cast<float>(rng.uniform(-amplitude, amplitude));
    return out;
}

inline Channel impulses(std::size_t length, std::size_t spacing, double amplitude) {
    Channel out(length, 0.0f);
    for (std::size_t i = spacing / 2; i < length; i += spacing)
        out[i] = static_cast<float>(amplitude);
    return out;
}

inline Channel silence(std::size_t length) { return Channel(length, 0.0f); }

// Values spread log-uniformly over the whole float subnormal range, both signs.
inline Channel subnormals(Rng &rng, std::size_t length) {
    const double smallest = std::numeric_limits<float>::denorm_min();
    const double firstNormal = std::numeric_limits<float>::min();
    const float largestSubnormal = std::nextafter(std::numeric_limits<float>::min(), 0.0f);
    Channel out(length);
    for (float &sample : out) {
        const double magnitude = smallest * std::pow(firstNormal / smallest, rng.uniform());
        const float value = std::min(static_cast<float>(magnitude), largestSubnormal);
        sample = rng.uniform() < 0.5 ? -value : value;
    }
    return out;
}

inline Channel concat(std::initializer_list<Channel> parts) {
    Channel out;
    for (const Channel &part : parts)
        out.insert(out.end(), part.begin(), part.end());
    return out;
}

inline Channel scaled(Channel channel, double gain) {
    for (float &sample : channel)
        sample = static_cast<float>(static_cast<double>(sample) * gain);
    return channel;
}

inline Channel added(Channel a, const Channel &b) {
    for (std::size_t i = 0; i < a.size() && i < b.size(); ++i)
        a[i] += b[i];
    return a;
}

inline Channel delayed(const Channel &channel, std::size_t samples) {
    return concat({silence(samples), channel});
}

inline Channel withoutMean(Channel channel) {
    double sum = 0.0;
    for (const float sample : channel)
        sum += sample;
    const double mean = channel.empty() ? 0.0 : sum / static_cast<double>(channel.size());
    for (float &sample : channel)
        sample = static_cast<float>(static_cast<double>(sample) - mean);
    return channel;
}

} // namespace analog_test
