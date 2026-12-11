#pragma once

// Measurement helpers in double precision, independent of anything in core/.

#include <cmath>
#include <complex>
#include <cstddef>
#include <numbers>
#include <stdexcept>
#include <vector>

namespace analog_test {

using Complex = std::complex<double>;

inline bool isPowerOfTwo(std::size_t n) { return n != 0 && (n & (n - 1)) == 0; }

// Iterative radix-2 FFT, forward (e^-j), unscaled.
inline void fftInPlace(std::vector<Complex> &data) {
    const std::size_t n = data.size();
    if (!isPowerOfTwo(n))
        throw std::invalid_argument("fftInPlace: size must be a power of two");
    for (std::size_t i = 1, j = 0; i < n; ++i) {
        std::size_t bit = n >> 1;
        for (; j & bit; bit >>= 1)
            j ^= bit;
        j ^= bit;
        if (i < j)
            std::swap(data[i], data[j]);
    }
    for (std::size_t length = 2; length <= n; length <<= 1) {
        const std::size_t half = length / 2;
        std::vector<Complex> twiddles(half);
        for (std::size_t k = 0; k < half; ++k)
            twiddles[k] = std::polar(1.0, -2.0 * std::numbers::pi * static_cast<double>(k) /
                                              static_cast<double>(length));
        for (std::size_t start = 0; start < n; start += length)
            for (std::size_t k = 0; k < half; ++k) {
                const Complex odd = data[start + k + half] * twiddles[k];
                data[start + k + half] = data[start + k] - odd;
                data[start + k] += odd;
            }
    }
}

// |X[k]| for k = 0..count/2 of a real block, rectangular window (for coherent tones only).
template <class Sample>
std::vector<double> magnitudeSpectrum(const Sample *samples, std::size_t count) {
    std::vector<Complex> data(count);
    for (std::size_t i = 0; i < count; ++i)
        data[i] = Complex(static_cast<double>(samples[i]), 0.0);
    fftInPlace(data);
    std::vector<double> magnitudes(count / 2 + 1);
    for (std::size_t k = 0; k < magnitudes.size(); ++k)
        magnitudes[k] = std::abs(data[k]);
    return magnitudes;
}

struct ResponsePoint {
    double fraction;          // frequency / sample rate
    double magnitudeDb;       // 20 log10 |H|
    double phaseDelaySamples; // -unwrapped phase / omega
};

// H(f) = sum h[n] e^{-j w (n - origin)} at each fraction of an ascending grid that starts close to
// 0 Hz; the phase is unwrapped along the grid, so the grid must be dense enough that the phase
// moves by well under pi between neighbours.
inline std::vector<ResponsePoint> responseFromImpulse(const std::vector<double> &h,
                                                      std::size_t origin,
                                                      const std::vector<double> &fractions) {
    std::vector<ResponsePoint> points;
    points.reserve(fractions.size());
    double unwrapped = 0.0;
    Complex previous(1.0, 0.0);
    for (const double fraction : fractions) {
        const double omega = 2.0 * std::numbers::pi * fraction;
        const Complex step = std::polar(1.0, -omega);
        Complex phasor = std::polar(1.0, omega * static_cast<double>(origin));
        Complex sum(0.0, 0.0);
        for (std::size_t n = 0; n < h.size(); ++n) {
            sum += h[n] * phasor;
            phasor *= step;
        }
        unwrapped += std::arg(sum / previous);
        previous = sum;
        points.push_back({fraction, 20.0 * std::log10(std::abs(sum)), -unwrapped / omega});
    }
    return points;
}

struct SineFit {
    double amplitude;
    double phaseDelaySamples; // in [0, period)
};

// Least-squares fit of y[n] = A sin(w (n - tau)) over [from, from + count), with the input taken as
// sin(w n).
template <class Sample>
SineFit fitSine(const Sample *y, std::size_t from, std::size_t count, double fraction) {
    const double omega = 2.0 * std::numbers::pi * fraction;
    double ss = 0.0, cc = 0.0, sc = 0.0, ys = 0.0, yc = 0.0;
    for (std::size_t n = from; n < from + count; ++n) {
        const double s = std::sin(omega * static_cast<double>(n));
        const double c = std::cos(omega * static_cast<double>(n));
        const double v = static_cast<double>(y[n]);
        ss += s * s;
        cc += c * c;
        sc += s * c;
        ys += v * s;
        yc += v * c;
    }
    const double det = ss * cc - sc * sc;
    const double a = (ys * cc - yc * sc) / det; // A cos(w tau)
    const double b = (yc * ss - ys * sc) / det; // -A sin(w tau)
    double phase = std::atan2(-b, a);
    if (phase < 0.0)
        phase += 2.0 * std::numbers::pi;
    return {std::hypot(a, b), phase / omega};
}

} // namespace analog_test
