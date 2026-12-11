#pragma once

// Two doubles (left, right) processed as one SSE2 register on x64, as two scalars elsewhere.
// Every operation is the IEEE operation the scalar code uses (add, mul, div, sqrt are correctly
// rounded in both forms), so each lane is bit-identical to the scalar expression written in the
// same order. Never let the compiler contract a * b + c into FMA here (no /fp:fast, -ffast-math).

#if defined(_M_X64) || defined(__x86_64__)
#include <emmintrin.h>
#define ANALOG_DOUBLE_PAIR_SSE2 1
#else
#include <cmath>
#endif

namespace analog::math {

#if defined(ANALOG_DOUBLE_PAIR_SSE2)

struct DoublePair {
    __m128d v;
};

inline DoublePair pairOf(double left, double right) noexcept { return {_mm_set_pd(right, left)}; }
inline DoublePair splat(double value) noexcept { return {_mm_set1_pd(value)}; }
inline double leftOf(DoublePair a) noexcept { return _mm_cvtsd_f64(a.v); }
inline double rightOf(DoublePair a) noexcept { return _mm_cvtsd_f64(_mm_unpackhi_pd(a.v, a.v)); }

inline DoublePair operator+(DoublePair a, DoublePair b) noexcept { return {_mm_add_pd(a.v, b.v)}; }
inline DoublePair operator-(DoublePair a, DoublePair b) noexcept { return {_mm_sub_pd(a.v, b.v)}; }
inline DoublePair operator*(DoublePair a, DoublePair b) noexcept { return {_mm_mul_pd(a.v, b.v)}; }
inline DoublePair operator/(DoublePair a, DoublePair b) noexcept { return {_mm_div_pd(a.v, b.v)}; }
inline DoublePair sqrt(DoublePair a) noexcept { return {_mm_sqrt_pd(a.v)}; }
inline DoublePair abs(DoublePair a) noexcept { return {_mm_andnot_pd(_mm_set1_pd(-0.0), a.v)}; }

// Lane masks: all bits set where true.
struct PairMask {
    __m128d v;
};
inline PairMask operator<(DoublePair a, DoublePair b) noexcept { return {_mm_cmplt_pd(a.v, b.v)}; }
inline PairMask operator>(DoublePair a, DoublePair b) noexcept { return {_mm_cmpgt_pd(a.v, b.v)}; }
inline PairMask operator<=(DoublePair a, DoublePair b) noexcept { return {_mm_cmple_pd(a.v, b.v)}; }
inline PairMask operator&(PairMask a, PairMask b) noexcept { return {_mm_and_pd(a.v, b.v)}; }
inline PairMask operator|(PairMask a, PairMask b) noexcept { return {_mm_or_pd(a.v, b.v)}; }
inline PairMask operator~(PairMask a) noexcept {
    return {_mm_xor_pd(a.v, _mm_castsi128_pd(_mm_set1_epi32(-1)))};
}
// Bit 0 = left lane, bit 1 = right lane.
inline int bitsOf(PairMask m) noexcept { return _mm_movemask_pd(m.v); }
inline PairMask maskOf(int bits) noexcept {
    return {_mm_castsi128_pd(_mm_set_epi64x((bits & 2) ? -1 : 0, (bits & 1) ? -1 : 0))};
}
// m ? a : b per lane.
inline DoublePair select(PairMask m, DoublePair a, DoublePair b) noexcept {
    return {_mm_or_pd(_mm_and_pd(m.v, a.v), _mm_andnot_pd(m.v, b.v))};
}

#else

struct DoublePair {
    double l;
    double r;
};

inline DoublePair pairOf(double left, double right) noexcept { return {left, right}; }
inline DoublePair splat(double value) noexcept { return {value, value}; }
inline double leftOf(DoublePair a) noexcept { return a.l; }
inline double rightOf(DoublePair a) noexcept { return a.r; }

inline DoublePair operator+(DoublePair a, DoublePair b) noexcept { return {a.l + b.l, a.r + b.r}; }
inline DoublePair operator-(DoublePair a, DoublePair b) noexcept { return {a.l - b.l, a.r - b.r}; }
inline DoublePair operator*(DoublePair a, DoublePair b) noexcept { return {a.l * b.l, a.r * b.r}; }
inline DoublePair operator/(DoublePair a, DoublePair b) noexcept { return {a.l / b.l, a.r / b.r}; }
inline DoublePair sqrt(DoublePair a) noexcept { return {std::sqrt(a.l), std::sqrt(a.r)}; }
inline DoublePair abs(DoublePair a) noexcept { return {std::abs(a.l), std::abs(a.r)}; }

struct PairMask {
    bool l;
    bool r;
};
inline PairMask operator<(DoublePair a, DoublePair b) noexcept { return {a.l < b.l, a.r < b.r}; }
inline PairMask operator>(DoublePair a, DoublePair b) noexcept { return {a.l > b.l, a.r > b.r}; }
inline PairMask operator<=(DoublePair a, DoublePair b) noexcept { return {a.l <= b.l, a.r <= b.r}; }
inline PairMask operator&(PairMask a, PairMask b) noexcept { return {a.l && b.l, a.r && b.r}; }
inline PairMask operator|(PairMask a, PairMask b) noexcept { return {a.l || b.l, a.r || b.r}; }
inline PairMask operator~(PairMask a) noexcept { return {!a.l, !a.r}; }
inline int bitsOf(PairMask m) noexcept { return (m.l ? 1 : 0) | (m.r ? 2 : 0); }
inline PairMask maskOf(int bits) noexcept { return {(bits & 1) != 0, (bits & 2) != 0}; }
inline DoublePair select(PairMask m, DoublePair a, DoublePair b) noexcept {
    return {m.l ? a.l : b.l, m.r ? a.r : b.r};
}

#endif

// std::clamp(v, lo, hi) exactly: v < lo ? lo : (hi < v ? hi : v).
inline DoublePair clampPair(DoublePair v, DoublePair lo, DoublePair hi) noexcept {
    return select(v < lo, lo, select(hi < v, hi, v));
}
// std::max(a, b) exactly: a < b ? b : a.
inline DoublePair maxPair(DoublePair a, DoublePair b) noexcept { return select(a < b, b, a); }
// std::min(a, b) exactly: b < a ? b : a.
inline DoublePair minPair(DoublePair a, DoublePair b) noexcept { return select(b < a, b, a); }

} // namespace analog::math
