#pragma once

// Plan shared/online-offline-oversampling, T01: compile-time choice of HIIR's 2x halfband
// up/down samplers. SSE on x64, NEON on arm64, scalar (FPU) elsewhere or when the build sets
// ANALOG_HALFBAND_SCALAR=1. AVX is deliberately not used: it is not baseline on x64.
//
// WARNING: the SIMD classes are over-aligned. Hold them by value only inside objects created with
// new / std::make_unique (C++17 aligned new), never in placement-new or malloc'd storage.
//
// T04 fix: an odd coefficient count always uses the FPU class, on every backend. HIIR's SSE and
// NEON classes run the allpasses two at a time and fill the spare lane of the last pair with a
// coefficient-1 allpass, y[n] = (x[n] - y[n-1]) + x[n-1], with its pole on the unit circle at
// z = -1. The float rounding error of every sample is never damped: the output drifts away from
// the FPU result as a random walk and keeps alternating at +-e forever after the input stops.

#include "hiir/Downsampler2xFpu.h"
#include "hiir/Upsampler2xFpu.h"

#include <string_view>
#include <type_traits>

#if defined(ANALOG_HALFBAND_SCALAR) && ANALOG_HALFBAND_SCALAR
#define ANALOG_HALFBAND_BACKEND_SCALAR 1
#elif defined(_M_X64) || defined(__x86_64__)
#define ANALOG_HALFBAND_BACKEND_SSE 1
#elif defined(_M_ARM64) || defined(__aarch64__)
#define ANALOG_HALFBAND_BACKEND_NEON 1
#else
#define ANALOG_HALFBAND_BACKEND_SCALAR 1
#endif

#if defined(ANALOG_HALFBAND_BACKEND_SSE)
#include "hiir/Downsampler2xSse.h"
#include "hiir/Upsampler2xSse.h"
#elif defined(ANALOG_HALFBAND_BACKEND_NEON)
#include "hiir/Downsampler2xNeon.h"
#include "hiir/Upsampler2xNeon.h"
#endif

namespace analog::shared {

template <int NC> inline constexpr bool halfbandUsesSimd = NC % 2 == 0;

#if defined(ANALOG_HALFBAND_BACKEND_SSE)
template <int NC>
using HalfbandUp =
    std::conditional_t<halfbandUsesSimd<NC>, hiir::Upsampler2xSse<NC>, hiir::Upsampler2xFpu<NC>>;
template <int NC>
using HalfbandDown = std::conditional_t<halfbandUsesSimd<NC>, hiir::Downsampler2xSse<NC>,
                                        hiir::Downsampler2xFpu<NC>>;
inline constexpr std::string_view halfbandBackendName = "sse";
#elif defined(ANALOG_HALFBAND_BACKEND_NEON)
template <int NC>
using HalfbandUp =
    std::conditional_t<halfbandUsesSimd<NC>, hiir::Upsampler2xNeon<NC>, hiir::Upsampler2xFpu<NC>>;
template <int NC>
using HalfbandDown = std::conditional_t<halfbandUsesSimd<NC>, hiir::Downsampler2xNeon<NC>,
                                        hiir::Downsampler2xFpu<NC>>;
inline constexpr std::string_view halfbandBackendName = "neon";
#else
template <int NC> using HalfbandUp = hiir::Upsampler2xFpu<NC>;
template <int NC> using HalfbandDown = hiir::Downsampler2xFpu<NC>;
inline constexpr std::string_view halfbandBackendName = "scalar";
#endif

} // namespace analog::shared
