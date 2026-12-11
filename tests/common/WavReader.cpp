#include "common/WavReader.h"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iterator>
#include <vector>

namespace analog_test {
namespace {

constexpr std::uint16_t kFormatPcm = 1;
constexpr std::uint16_t kFormatFloat = 3;
constexpr std::uint16_t kFormatExtensible = 0xFFFE;

std::uint32_t readU32(const unsigned char *p) {
    return static_cast<std::uint32_t>(p[0]) | (static_cast<std::uint32_t>(p[1]) << 8) |
           (static_cast<std::uint32_t>(p[2]) << 16) | (static_cast<std::uint32_t>(p[3]) << 24);
}

std::uint16_t readU16(const unsigned char *p) {
    return static_cast<std::uint16_t>(p[0] | (p[1] << 8));
}

struct Format {
    std::uint16_t code = 0;
    std::uint16_t channels = 0;
    std::uint32_t sampleRate = 0;
    std::uint16_t bits = 0;
};

double decodeSample(const unsigned char *p, const Format &format) {
    if (format.code == kFormatFloat) {
        if (format.bits == 32) {
            float value;
            std::memcpy(&value, p, sizeof value);
            return value;
        }
        double value;
        std::memcpy(&value, p, sizeof value);
        return value;
    }
    switch (format.bits) {
    case 16:
        return static_cast<std::int16_t>(readU16(p)) / 32768.0;
    case 24: {
        std::int32_t value = static_cast<std::int32_t>(p[0] | (p[1] << 8) | (p[2] << 16));
        if (value & 0x800000)
            value -= 0x1000000;
        return value / 8388608.0;
    }
    default:
        return static_cast<std::int32_t>(readU32(p)) / 2147483648.0;
    }
}

bool supported(const Format &format) {
    if (format.code == kFormatPcm)
        return format.bits == 16 || format.bits == 24 || format.bits == 32;
    if (format.code == kFormatFloat)
        return format.bits == 32 || format.bits == 64;
    return false;
}

} // namespace

WavFile readWav(const std::filesystem::path &path) {
    WavFile result;
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        result.error = "cannot open the file";
        return result;
    }
    const std::vector<unsigned char> bytes((std::istreambuf_iterator<char>(file)),
                                           std::istreambuf_iterator<char>());
    if (bytes.size() < 12 || std::memcmp(bytes.data(), "RIFF", 4) != 0 ||
        std::memcmp(bytes.data() + 8, "WAVE", 4) != 0) {
        result.error = bytes.size() >= 4 && std::memcmp(bytes.data(), "OggS", 4) == 0
                           ? "not RIFF/WAVE: the file is Ogg (compressed); decode it to PCM first"
                           : "not a RIFF/WAVE file";
        return result;
    }
    Format format;
    const unsigned char *data = nullptr;
    std::size_t dataSize = 0;
    std::size_t position = 12;
    while (position + 8 <= bytes.size()) {
        const unsigned char *chunk = bytes.data() + position;
        const std::uint32_t size = readU32(chunk + 4);
        const std::size_t available = bytes.size() - (position + 8);
        if (std::memcmp(chunk, "fmt ", 4) == 0 && size >= 16 && available >= 16) {
            format.code = readU16(chunk + 8);
            format.channels = readU16(chunk + 10);
            format.sampleRate = readU32(chunk + 12);
            format.bits = readU16(chunk + 22);
            if (format.code == kFormatExtensible && size >= 26 && available >= 26)
                format.code = readU16(chunk + 32); // first two bytes of the sub-format GUID
        } else if (std::memcmp(chunk, "data", 4) == 0) {
            data = chunk + 8;
            dataSize = std::min<std::size_t>(size, available);
        }
        position += 8 + size + (size & 1u);
    }
    if (data == nullptr || format.channels == 0 || format.sampleRate == 0) {
        result.error = "no fmt or data chunk";
        return result;
    }
    if (!supported(format)) {
        result.error = "unsupported sample format (code " + std::to_string(format.code) + ", " +
                       std::to_string(format.bits) + " bits)";
        return result;
    }
    const std::size_t frameBytes = static_cast<std::size_t>(format.channels) * (format.bits / 8);
    const std::size_t frames = dataSize / frameBytes;
    result.sampleRate = format.sampleRate;
    result.channels.assign(format.channels, Channel(frames));
    for (std::size_t frame = 0; frame < frames; ++frame)
        for (std::size_t c = 0; c < format.channels; ++c)
            result.channels[c][frame] = static_cast<float>(
                decodeSample(data + frame * frameBytes + c * (format.bits / 8), format));
    return result;
}

} // namespace analog_test
