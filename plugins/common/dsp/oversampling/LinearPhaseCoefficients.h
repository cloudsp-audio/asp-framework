#pragma once

// DERIVED: equiripple-120 halfbands (lab stage P3e, lp-equiripple120), copied unchanged from
// AlgorithmCoefficients.h of the owner's separate DSP lab tree, made by its
// design/design_algorithms.py: Parks-McClellan, Vaidyanathan-Nguyen halfband, 120 dB,
// transition widths 0.04648 / 0.2732 / 0.3866 / 0.4433 of the stage's high rate.
// Replaces the Kaiser-120 tables of design/design_halfband_fir.py (owner's choice, 2026-11-29);
// that script no longer reproduces this file.
// Table N holds the non-zero taps on one side of the centre c, nearest first:
// h[c +- (2j+1)] = linearPhaseStageN[j], h[c] = 1/2, all other taps 0. Length L = 4k+3.
// Ripple and stopband are the design script's own measurement with the taps rounded to float32.
// Stage 0: L = 171, passband ripple +-7.54e-06 dB, stopband -121.2 dB.
// Stage 1: L = 27, passband ripple +-3.64e-06 dB, stopband -127.6 dB.

#include <array>

namespace analog::shared {

// clang-format off
inline constexpr std::array<double, 43> linearPhaseStage0 = {
    0.3180583507392234,
    -0.10535159482672933,
    0.062416502800816155,
    -0.04374433295855971,
    0.03317101367663819,
    -0.02629083714420071,
    0.0214113014948079,
    -0.017744037222126672,
    0.014872697701331868,
    -0.012556900811216265,
    0.010648195222943913,
    -0.009049869341509115,
    0.007696057166543346,
    -0.006540140923864303,
    0.005547967003872179,
    -0.004693704893666977,
    0.003957230547969712,
    -0.003322426275942643,
    0.0027760514703630726,
    -0.0023069797136744405,
    0.0019056763602209195,
    -0.0015638371645740486,
    0.0012741371679620057,
    -0.001030055302364314,
    0.0008257506034267243,
    -0.0006559741439650441,
    0.0005160054309874949,
    -0.0004016050512476938,
    0.0003089780791930776,
    -0.00023474355206735004,
    0.00017590720795203048,
    -0.0001298369322730937,
    9.423855456163541e-05,
    -6.713027573968552e-05,
    4.681793761220737e-05,
    -3.1870416903603116e-05,
    2.109274051874545e-05,
    -1.3500419823125767e-05,
    8.295526592913778e-06,
    -4.840752568070424e-06,
    2.636189875944867e-06,
    -1.299187160441832e-06,
    6.136867632339542e-07,
};

inline constexpr std::array<double, 7> linearPhaseStage1 = {
    0.3100334746795442,
    -0.08354113153271482,
    0.03239277032395133,
    -0.011651175798158046,
    0.003382819305626312,
    -0.0006915434770935688,
    7.478649884461901e-05,
};


// clang-format on

} // namespace analog::shared
