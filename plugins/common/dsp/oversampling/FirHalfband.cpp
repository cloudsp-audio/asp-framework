#include "dsp/oversampling/FirHalfband.h"

#include <algorithm>
#include <cstddef>
#include <stdexcept>

#if defined(_M_X64) || defined(__x86_64__)
#include <xmmintrin.h>
#define ANALOG_FIR_SSE 1
#endif

namespace analog::shared {
namespace {

// Bounds the working buffers whatever block size the caller prepares for.
constexpr int maxChunkSize = 256;

std::vector<float> toFloatTaps(std::span<const double> halfTaps, double scale) {
    if (halfTaps.empty()) {
        throw std::invalid_argument("FirHalfband: no taps");
    }
    std::vector<float> taps(halfTaps.size());
    std::transform(halfTaps.begin(), halfTaps.end(), taps.begin(),
                   [scale](double tap) { return static_cast<float>(tap * scale); });
    return taps;
}

int chunkSizeFor(int maxSamples) noexcept { return std::clamp(maxSamples, 1, maxChunkSize); }

// sums[i] = sum over j, outermost tap first, of taps[j] * (x[i + k + 1 + j] + x[i + k - j]):
// the folded symmetric phase, where x[i + k + 1 + j] and x[i + k - j] sit 2j+1 high-rate samples
// either side of the centre. The fixed tap order per sample keeps any chunking bit-exact.
// Each output's sum stays in a register over all taps (8 outputs at a time on x64); the
// per-output operation order is the one above, so the result is bit-identical to the plain loop.
void foldedPhase(float *sums, const float *x, const std::vector<float> &taps, int count) noexcept {
    const int k = static_cast<int>(taps.size()) - 1;
    const float *const tap = taps.data();
    int i = 0;
#if defined(ANALOG_FIR_SSE)
    for (; i + 8 <= count; i += 8) {
        __m128 low = _mm_setzero_ps();
        __m128 high = _mm_setzero_ps();
        for (int j = k; j >= 0; --j) {
            const __m128 weight = _mm_set1_ps(tap[j]);
            const float *later = x + (k + 1 + j) + i;
            const float *earlier = x + (k - j) + i;
            low = _mm_add_ps(
                low, _mm_mul_ps(weight, _mm_add_ps(_mm_loadu_ps(later), _mm_loadu_ps(earlier))));
            high = _mm_add_ps(high, _mm_mul_ps(weight, _mm_add_ps(_mm_loadu_ps(later + 4),
                                                                  _mm_loadu_ps(earlier + 4))));
        }
        _mm_storeu_ps(sums + i, low);
        _mm_storeu_ps(sums + i + 4, high);
    }
#endif
    for (; i < count; ++i) {
        float sum = 0.0f;
        for (int j = k; j >= 0; --j)
            sum += tap[j] * (x[k + 1 + j + i] + x[k - j + i]);
        sums[i] = sum;
    }
}

} // namespace

// --- up ------------------------------------------------------------------------------------------

void FirHalfbandUp::prepare(std::span<const double> halfTaps, int maxInputSamples) {
    taps_ = toFloatTaps(halfTaps, 2.0);
    historySize_ = 2 * static_cast<int>(taps_.size()) - 1;
    chunkSize_ = chunkSizeFor(maxInputSamples);
    history_.assign(static_cast<std::size_t>(historySize_ + chunkSize_), 0.0f);
    sums_.assign(static_cast<std::size_t>(chunkSize_), 0.0f);
}

void FirHalfbandUp::reset() noexcept { std::fill(history_.begin(), history_.end(), 0.0f); }

void FirHalfbandUp::process(float *out, const float *in, int inSamples) noexcept {
    for (int start = 0; start < inSamples; start += chunkSize_) {
        processChunk(out + 2 * static_cast<std::ptrdiff_t>(start), in + start,
                     std::min(chunkSize_, inSamples - start));
    }
}

// spec D-048: zero-stuffed input filtered by 2h. Input m lands at high-rate index 2m and the centre
// tap at c = 2k+1 (odd), so out[2m+1] = x[m-k] (centre phase) and out[2m] is the folded phase.
void FirHalfbandUp::processChunk(float *out, const float *in, int inSamples) noexcept {
    float *const x = history_.data();
    std::copy_n(in, inSamples, x + historySize_);
    foldedPhase(sums_.data(), x, taps_, inSamples);
    const float *const centre = x + (historySize_ + 1) / 2;
    for (int i = 0; i < inSamples; ++i) {
        out[2 * i] = sums_[static_cast<std::size_t>(i)];
        out[2 * i + 1] = centre[i];
    }
    std::copy_n(x + inSamples, historySize_, x);
}

// --- down ----------------------------------------------------------------------------------------

void FirHalfbandDown::prepare(std::span<const double> halfTaps, int maxOutputSamples) {
    taps_ = toFloatTaps(halfTaps, 1.0);
    oddHistorySize_ = static_cast<int>(taps_.size());
    evenHistorySize_ = 2 * oddHistorySize_ - 1;
    chunkSize_ = chunkSizeFor(maxOutputSamples);
    even_.assign(static_cast<std::size_t>(evenHistorySize_ + chunkSize_), 0.0f);
    odd_.assign(static_cast<std::size_t>(oddHistorySize_ + chunkSize_), 0.0f);
}

void FirHalfbandDown::reset() noexcept {
    std::fill(even_.begin(), even_.end(), 0.0f);
    std::fill(odd_.begin(), odd_.end(), 0.0f);
}

void FirHalfbandDown::process(float *out, const float *in, int outSamples) noexcept {
    for (int start = 0; start < outSamples; start += chunkSize_) {
        processChunk(out + start, in + 2 * static_cast<std::ptrdiff_t>(start),
                     std::min(chunkSize_, outSamples - start));
    }
}

// spec D-048: out[m] = (h * v)[2m]. The even-index inputs meet the folded taps and the odd-index
// input v[2m - c] = v[2(m-k-1)+1] meets the centre tap 1/2. The whole chunk of in is read before
// out is written, so out may overlap the start of in.
void FirHalfbandDown::processChunk(float *out, const float *in, int outSamples) noexcept {
    float *const even = even_.data();
    float *const odd = odd_.data();
    for (int i = 0; i < outSamples; ++i) {
        even[evenHistorySize_ + i] = in[2 * i];
        odd[oddHistorySize_ + i] = in[2 * i + 1];
    }
    foldedPhase(out, even, taps_, outSamples);
    for (int i = 0; i < outSamples; ++i) {
        out[i] += 0.5f * odd[i];
    }
    std::copy_n(even + outSamples, evenHistorySize_, even);
    std::copy_n(odd + outSamples, oddHistorySize_, odd);
}

} // namespace analog::shared
