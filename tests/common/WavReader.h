#pragma once

// Plan shared/oversampling-phase-modes T18: reads WAV files in place for the real-file tests.
// Standard library only. Supports RIFF/WAVE with PCM 16/24/32-bit integer and 32/64-bit float
// samples (plain or WAVE_FORMAT_EXTENSIBLE); anything else is reported, not guessed.

#include "signals/TestSignals.h"

#include <filesystem>
#include <string>

namespace analog_test {

struct WavFile {
    double sampleRate = 0.0;
    Buffer channels;   // one Channel per file channel, samples as float in [-1, 1]
    std::string error; // empty on success
};

[[nodiscard]] WavFile readWav(const std::filesystem::path &path);

} // namespace analog_test
