// Plan pullteq-pa1-S1-T01, test rt_denormal_guard.
#include "common/FpControl.h"
#include "components/realtime/ScopedDenormalFlush.h"

#include <catch2/catch_test_macros.hpp>

#include <bit>
#include <cstdint>
#include <limits>
#include <type_traits>

using analog::realtime::ScopedDenormalFlush;
namespace fp = analog_test::fp;

static_assert(!std::is_copy_constructible_v<ScopedDenormalFlush>);
static_assert(!std::is_copy_assignable_v<ScopedDenormalFlush>);
static_assert(!std::is_move_constructible_v<ScopedDenormalFlush>);
static_assert(!std::is_move_assignable_v<ScopedDenormalFlush>);
static_assert(std::is_nothrow_default_constructible_v<ScopedDenormalFlush>);
static_assert(std::is_nothrow_destructible_v<ScopedDenormalFlush>);

namespace {

// volatile operands stop the compiler from folding the arithmetic at compile time.
float floatUnderflowResult() noexcept {
    volatile float smallestNormal = std::numeric_limits<float>::min();
    volatile float half = 0.5f;
    return smallestNormal * half;
}

float floatSubnormalInputResult() noexcept {
    volatile float subnormal = std::numeric_limits<float>::denorm_min();
    volatile float one = 1.0f;
    return subnormal * one;
}

double doubleUnderflowResult() noexcept {
    volatile double smallestNormal = std::numeric_limits<double>::min();
    volatile double half = 0.5;
    return smallestNormal * half;
}

double doubleSubnormalInputResult() noexcept {
    volatile double subnormal = std::numeric_limits<double>::denorm_min();
    volatile double one = 1.0;
    return subnormal * one;
}

// Bit tests, because a comparison with 0 is itself subject to DAZ inside the scope.
bool isZero(float value) { return (std::bit_cast<std::uint32_t>(value) & 0x7FFFFFFFu) == 0; }

bool isZero(double value) {
    return (std::bit_cast<std::uint64_t>(value) & 0x7FFFFFFFFFFFFFFFull) == 0;
}

bool isSubnormal(float value) {
    const std::uint32_t bits = std::bit_cast<std::uint32_t>(value) & 0x7FFFFFFFu;
    return bits != 0 && (bits & 0x7F800000u) == 0;
}

bool isSubnormal(double value) {
    const std::uint64_t bits = std::bit_cast<std::uint64_t>(value) & 0x7FFFFFFFFFFFFFFFull;
    return bits != 0 && (bits & 0x7FF0000000000000ull) == 0;
}

void checkArithmeticFlushes() {
    CHECK(isZero(floatUnderflowResult()));
    CHECK(isZero(floatSubnormalInputResult()));
    CHECK(isZero(doubleUnderflowResult()));
    CHECK(isZero(doubleSubnormalInputResult()));
}

void checkArithmeticKeepsSubnormals() {
    CHECK(isSubnormal(floatUnderflowResult()));
    CHECK(isSubnormal(floatSubnormalInputResult()));
    CHECK(isSubnormal(doubleUnderflowResult()));
    CHECK(isSubnormal(doubleSubnormalInputResult()));
}

} // namespace

TEST_CASE("rt_denormal_guard: subnormal arithmetic flushes inside the scope", "[rt]") {
    if constexpr (!fp::kSupported) {
        SKIP("FTZ/DAZ is only defined for x86-64 and AArch64; the guard is a no-op here");
    } else {
        const fp::StateRestorer restoreAfterTest;
        fp::write(fp::kDefaultControl);
        INFO("precondition: the default FP state keeps subnormals");
        checkArithmeticKeepsSubnormals();
        {
            const ScopedDenormalFlush guard;
            CHECK((fp::control() & fp::kFlushBits) == fp::kFlushBits);
            checkArithmeticFlushes();
        }
        checkArithmeticKeepsSubnormals();
    }
}

TEST_CASE("rt_denormal_guard: prior FP control state is bit-identical after the scope", "[rt]") {
    if constexpr (!fp::kSupported) {
        SKIP("FTZ/DAZ is only defined for x86-64 and AArch64; the guard is a no-op here");
    } else {
        const fp::StateRestorer restoreAfterTest;
        const std::uint64_t priorStates[] = {
            fp::kDefaultControl,
            fp::kDefaultControl | fp::kRoundTowardZero,
            fp::kDefaultControl | fp::kFlushBits,
            fp::kDefaultControl | fp::kOtherControlBit,
            fp::kDefaultControl | fp::kFlushBits | fp::kRoundTowardZero,
        };
        for (const std::uint64_t prior : priorStates) {
            fp::write(prior);
            const std::uint64_t before = fp::control();
            INFO("prior control state 0x" << std::hex << before);
            {
                const ScopedDenormalFlush guard;
                CHECK((fp::control() & fp::kFlushBits) == fp::kFlushBits);
                checkArithmeticFlushes();
            }
            CHECK(fp::control() == before);
        }
    }
}

TEST_CASE("rt_denormal_guard: nested scopes restore correctly", "[rt]") {
    if constexpr (!fp::kSupported) {
        SKIP("FTZ/DAZ is only defined for x86-64 and AArch64; the guard is a no-op here");
    } else {
        const fp::StateRestorer restoreAfterTest;
        const std::uint64_t priorStates[] = {fp::kDefaultControl,
                                             fp::kDefaultControl | fp::kRoundTowardZero};
        for (const std::uint64_t prior : priorStates) {
            fp::write(prior);
            const std::uint64_t before = fp::control();
            INFO("prior control state 0x" << std::hex << before);
            {
                const ScopedDenormalFlush outer;
                const std::uint64_t outerState = fp::control();
                {
                    const ScopedDenormalFlush inner;
                    CHECK((fp::control() & fp::kFlushBits) == fp::kFlushBits);
                    checkArithmeticFlushes();
                }
                CHECK(fp::control() == outerState);
                checkArithmeticFlushes();
            }
            CHECK(fp::control() == before);
            if (prior == fp::kDefaultControl)
                checkArithmeticKeepsSubnormals();
        }
    }
}
