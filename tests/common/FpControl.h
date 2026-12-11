#pragma once

#include <cstdint>

#if defined(_M_X64) || defined(__x86_64__)
#include <xmmintrin.h>
#define ANALOG_TEST_FP_X86_64 1
#elif defined(__aarch64__) || defined(_M_ARM64)
#if defined(_MSC_VER) && !defined(__clang__)
#include <intrin.h>
#endif
#define ANALOG_TEST_FP_AARCH64 1
#endif

// Direct access to the FP control register, independent of the code under test.
namespace analog_test::fp {

#if defined(ANALOG_TEST_FP_X86_64)

inline constexpr bool kSupported = true;
// MXCSR: bits 0-5 are sticky status flags; bits 6-15 are control (DAZ = bit 6, FTZ = bit 15).
inline constexpr std::uint64_t kControlMask = 0xFFC0;
inline constexpr std::uint64_t kFlushBits = 0x8040;
inline constexpr std::uint64_t kDefaultControl = 0x1F80;
inline constexpr std::uint64_t kRoundTowardZero = 0x6000;
inline constexpr std::uint64_t kOtherControlBit = 0x0040;

inline std::uint64_t read() noexcept { return _mm_getcsr(); }
inline void write(std::uint64_t value) noexcept { _mm_setcsr(static_cast<unsigned int>(value)); }

#elif defined(ANALOG_TEST_FP_AARCH64)

inline constexpr bool kSupported = true;
// FPCR holds control only (status is in FPSR). FZ = bit 24 flushes subnormal inputs and outputs.
inline constexpr std::uint64_t kControlMask = ~std::uint64_t{0};
inline constexpr std::uint64_t kFlushBits = std::uint64_t{1} << 24;
inline constexpr std::uint64_t kDefaultControl = 0;
inline constexpr std::uint64_t kRoundTowardZero = std::uint64_t{3} << 22;
inline constexpr std::uint64_t kOtherControlBit = std::uint64_t{1} << 25;

#if defined(_MSC_VER) && !defined(__clang__)
// 0x5A20 = ARM64_SYSREG(3, 3, 4, 4, 0), the FPCR encoding.
inline std::uint64_t read() noexcept { return static_cast<std::uint64_t>(_ReadStatusReg(0x5A20)); }
inline void write(std::uint64_t value) noexcept {
    _WriteStatusReg(0x5A20, static_cast<__int64>(value));
}
#else
inline std::uint64_t read() noexcept {
    std::uint64_t value;
    __asm__ __volatile__("mrs %0, fpcr" : "=r"(value));
    return value;
}
inline void write(std::uint64_t value) noexcept {
    __asm__ __volatile__("msr fpcr, %0" : : "r"(value));
}
#endif

#else

inline constexpr bool kSupported = false;
inline constexpr std::uint64_t kControlMask = 0;
inline constexpr std::uint64_t kFlushBits = 0;
inline constexpr std::uint64_t kDefaultControl = 0;
inline constexpr std::uint64_t kRoundTowardZero = 0;
inline constexpr std::uint64_t kOtherControlBit = 0;

inline std::uint64_t read() noexcept { return 0; }
inline void write(std::uint64_t) noexcept {}

#endif

inline std::uint64_t control() noexcept { return read() & kControlMask; }

class StateRestorer {
  public:
    StateRestorer() noexcept : saved_(read()) {}
    ~StateRestorer() { write(saved_); }
    StateRestorer(const StateRestorer &) = delete;
    StateRestorer &operator=(const StateRestorer &) = delete;

  private:
    std::uint64_t saved_;
};

} // namespace analog_test::fp
