#pragma once

// Plan shared/oversampling-phase-modes T05 (D-048): one-channel 2x up and down stages of a
// symmetric FIR halfband of length L = 4k+3, run polyphase. The taps come from
// LinearPhaseCoefficients.h: halfTaps[j] = h[c +- (2j+1)], h[c] = 1/2, all other taps 0.
// The centre phase is a pure delay; the other phase folds the symmetric taps (k+1 multiplies).
// Each direction delays by c = (L-1)/2 = 2k+1 samples at the high rate, so up + down = L-1.
// Taps are stored and accumulated in float. Any block size works: the stages process internally
// in chunks of at most the prepared size.

#include <span>
#include <vector>

namespace analog::shared {

class FirHalfbandUp {
  public:
    // Allocates. Throws std::invalid_argument if halfTaps is empty.
    void prepare(std::span<const double> halfTaps, int maxInputSamples);
    void reset() noexcept;
    // out receives 2 x inSamples samples and must not overlap in.
    void process(float *out, const float *in, int inSamples) noexcept;
    [[nodiscard]] int delayOutputSamples() const noexcept { return historySize_; }

  private:
    void processChunk(float *out, const float *in, int inSamples) noexcept;

    std::vector<float> taps_;    // 2 x halfTaps: zero stuffing halves the level
    std::vector<float> history_; // historySize_ past inputs, then the chunk
    std::vector<float> sums_;    // filtered phase of the chunk
    int historySize_ = 0;        // 2k+1
    int chunkSize_ = 1;
};

class FirHalfbandDown {
  public:
    // Allocates. Throws std::invalid_argument if halfTaps is empty.
    void prepare(std::span<const double> halfTaps, int maxOutputSamples);
    void reset() noexcept;
    // Reads 2 x outSamples samples from in. out may point at the start of in (in place).
    void process(float *out, const float *in, int outSamples) noexcept;
    [[nodiscard]] int delayInputSamples() const noexcept { return evenHistorySize_; }

  private:
    void processChunk(float *out, const float *in, int outSamples) noexcept;

    std::vector<float> taps_;
    std::vector<float> even_; // evenHistorySize_ past even-index inputs, then the chunk's
    std::vector<float> odd_;  // oddHistorySize_ past odd-index inputs, then the chunk's
    int evenHistorySize_ = 0; // 2k+1
    int oddHistorySize_ = 0;  // k+1
    int chunkSize_ = 1;
};

} // namespace analog::shared
