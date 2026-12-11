#pragma once

namespace analog::transformer {

// Generator EMF behind generatorOhms -> ideal 1:n transformer -> terminationOhms
// across the secondary. turnsRatio is secondary:primary. terminationOhms may be
// +infinity (unterminated secondary).
struct TransformerSourceParams {
    double generatorOhms;   // [0, 100000]
    double turnsRatio;      // (0, 100]
    double terminationOhms; // (0, +inf]
};

// Thevenin equivalent at the secondary, referred to the generator EMF.
// seriesOhms may be exactly 0: consumers must treat that as an ideal voltage
// source and never divide by it.
struct TheveninSource {
    double emfGain;
    double seriesOhms;
};

[[nodiscard]] bool isValid(const TransformerSourceParams &params) noexcept;

// Precondition: isValid(params).
[[nodiscard]] TheveninSource computeTheveninSource(const TransformerSourceParams &params) noexcept;

} // namespace analog::transformer
