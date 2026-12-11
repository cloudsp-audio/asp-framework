#pragma once

namespace analog::network {

// A resistor, inductor and capacitor in series between two nodes, discretized with the
// trapezoidal rule. ohms and henries may be 0, so the same type also models a plain
// capacitor or a series R-C. The state holds physical quantities, so the values may
// change between samples.
struct SeriesRlcValues {
    double ohms;
    double henries;
    double farads;
};

// Companion model: `conductance` in parallel with a history source.
struct SeriesRlcCompanion {
    double conductance;
    double capacitorStep; // T / (2C)
    double inductorStep;  // 2L / T
};

struct SeriesRlcState {
    double capacitorVolts = 0.0;
    double amps = 0.0;
    double inductorVolts = 0.0;
};

[[nodiscard]] inline SeriesRlcCompanion makeCompanion(const SeriesRlcValues &values,
                                                      double samplePeriod) noexcept {
    const double capacitorStep = samplePeriod / (2.0 * values.farads);
    const double inductorStep = 2.0 * values.henries / samplePeriod;
    return {1.0 / (values.ohms + inductorStep + capacitorStep), capacitorStep, inductorStep};
}

// Branch current = conductance * (branch volts - historyVolts).
[[nodiscard]] inline double historyVolts(const SeriesRlcCompanion &companion,
                                         const SeriesRlcState &state) noexcept {
    return state.capacitorVolts + (companion.capacitorStep - companion.inductorStep) * state.amps -
           state.inductorVolts;
}

inline void advance(const SeriesRlcCompanion &companion, SeriesRlcState &state,
                    double branchVolts) noexcept {
    const double amps = companion.conductance * (branchVolts - historyVolts(companion, state));
    state.inductorVolts = companion.inductorStep * (amps - state.amps) - state.inductorVolts;
    state.capacitorVolts += companion.capacitorStep * (amps + state.amps);
    state.amps = amps;
}

} // namespace analog::network
