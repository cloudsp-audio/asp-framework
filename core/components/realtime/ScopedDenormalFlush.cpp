#include "components/realtime/ScopedDenormalFlush.h"

#if defined(__x86_64__) || defined(_M_X64)
#define ANALOG_RT_DENORMAL_X86_64 1
#include <xmmintrin.h>
#elif defined(__aarch64__) || defined(_M_ARM64)
#define ANALOG_RT_DENORMAL_AARCH64 1
#if defined(_MSC_VER) && !defined(__clang__)
#include <intrin.h>
#endif
#endif

namespace analog::realtime {

namespace {

#if defined(ANALOG_RT_DENORMAL_X86_64)

constexpr std::uint32_t mxcsrFlushToZero = 1u << 15;
constexpr std::uint32_t mxcsrDenormalsAreZero = 1u << 6;

std::uint64_t readControlState() noexcept { return _mm_getcsr(); }

void writeControlState(std::uint64_t state) noexcept {
    _mm_setcsr(static_cast<unsigned int>(state));
}

std::uint64_t withDenormalsFlushed(std::uint64_t state) noexcept {
    return state | mxcsrFlushToZero | mxcsrDenormalsAreZero;
}

#elif defined(ANALOG_RT_DENORMAL_AARCH64)

// FPCR.FZ flushes denormal inputs and outputs of single and double precision ops.
constexpr std::uint64_t fpcrFlushToZero = std::uint64_t{1} << 24;

#if defined(_MSC_VER) && !defined(__clang__)
// ARM64_SYSREG(3, 3, 4, 4, 0) encodes FPCR for _ReadStatusReg/_WriteStatusReg.
constexpr int msvcFpcrRegister = 0x5A20;

std::uint64_t readControlState() noexcept {
    return static_cast<std::uint64_t>(_ReadStatusReg(msvcFpcrRegister));
}

void writeControlState(std::uint64_t state) noexcept {
    _WriteStatusReg(msvcFpcrRegister, static_cast<__int64>(state));
}
#else
std::uint64_t readControlState() noexcept {
    std::uint64_t state = 0;
    __asm__ __volatile__("mrs %0, fpcr" : "=r"(state));
    return state;
}

void writeControlState(std::uint64_t state) noexcept {
    __asm__ __volatile__("msr fpcr, %0" : : "r"(state));
}
#endif

std::uint64_t withDenormalsFlushed(std::uint64_t state) noexcept { return state | fpcrFlushToZero; }

#else

std::uint64_t readControlState() noexcept { return 0; }

void writeControlState(std::uint64_t) noexcept {}

std::uint64_t withDenormalsFlushed(std::uint64_t state) noexcept { return state; }

#endif

} // namespace

ScopedDenormalFlush::ScopedDenormalFlush() noexcept : previousControlState_(readControlState()) {
    writeControlState(withDenormalsFlushed(previousControlState_));
}

ScopedDenormalFlush::~ScopedDenormalFlush() noexcept { writeControlState(previousControlState_); }

} // namespace analog::realtime
