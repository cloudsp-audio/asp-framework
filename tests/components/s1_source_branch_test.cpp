// Plan pullteq-pa1-S1-T02, test s1_source_branch.
#include "components/transformer/TransformerSourceBranch.h"
#include "signals/TestSignals.h"

#include <catch2/catch_get_random_seed.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>

using analog::transformer::computeTheveninSource;
using analog::transformer::isValid;
using analog::transformer::TheveninSource;
using analog::transformer::TransformerSourceParams;
using Catch::Matchers::WithinRel;

namespace {

constexpr double kInf = std::numeric_limits<double>::infinity();
constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();

// Set by dsp-tester (dsp-metrics has no default for closed-form checks). Differently arranged
// double formulas agree to a few ulp; 1e-12 relative leaves headroom without hiding real errors.
constexpr double kRelativeTolerance = 1e-12;
constexpr std::uint64_t kFrozenGridSeed = 20261112;
constexpr int kGridPoints = 10000;

struct Expected {
    double emfGain;
    double seriesOhms;
};

TransformerSourceParams params(double generatorOhms, double turnsRatio, double terminationOhms) {
    return {.generatorOhms = generatorOhms,
            .turnsRatio = turnsRatio,
            .terminationOhms = terminationOhms};
}

// Independent derivation: refer the generator to the secondary (EMF x n, resistance x n^2), then
// take the Thevenin equivalent of that source loaded by the termination.
Expected closedForm(const TransformerSourceParams &p) {
    const double n = p.turnsRatio;
    const double referred = n * n * p.generatorOhms;
    if (std::isinf(p.terminationOhms))
        return {n, referred};
    if (referred == 0.0)
        return {n, 0.0};
    return {n / (1.0 + referred / p.terminationOhms),
            1.0 / (1.0 / referred + 1.0 / p.terminationOhms)};
}

void checkMatchesClosedForm(const TransformerSourceParams &p) {
    INFO("Rg = " << p.generatorOhms << ", n = " << p.turnsRatio << ", Rt = " << p.terminationOhms);
    REQUIRE(isValid(p));
    const TheveninSource got = computeTheveninSource(p);
    const Expected want = closedForm(p);
    REQUIRE(std::isfinite(got.emfGain));
    REQUIRE(std::isfinite(got.seriesOhms));
    REQUIRE_THAT(got.emfGain, WithinRel(want.emfGain, kRelativeTolerance));
    if (want.seriesOhms == 0.0)
        REQUIRE(got.seriesOhms == 0.0);
    else
        REQUIRE_THAT(got.seriesOhms, WithinRel(want.seriesOhms, kRelativeTolerance));

    const double referred = p.turnsRatio * p.turnsRatio * p.generatorOhms;
    const double slack = 1.0 + kRelativeTolerance;
    REQUIRE(got.seriesOhms >= 0.0);
    REQUIRE(got.seriesOhms <= std::min(referred, p.terminationOhms) * slack);
    REQUIRE(got.emfGain > 0.0);
    REQUIRE(got.emfGain <= p.turnsRatio * slack);
}

double logUniform(analog_test::Rng &rng, double lo, double hi) {
    return std::clamp(lo * std::pow(hi / lo, rng.uniform()), lo, hi);
}

// Full ranges from the plan; about 10% each of Rg = 0 and Rt = +inf.
TransformerSourceParams randomParams(analog_test::Rng &rng) {
    const double generatorOhms = rng.uniform() < 0.1 ? 0.0 : logUniform(rng, 1e-3, 1e5);
    const double turnsRatio = logUniform(rng, 1e-3, 100.0);
    const double terminationOhms = rng.uniform() < 0.1 ? kInf : logUniform(rng, 1e-3, 1e9);
    return params(generatorOhms, turnsRatio, terminationOhms);
}

void checkRandomGrid(std::uint64_t seed) {
    INFO("grid seed " << seed);
    analog_test::Rng rng(seed);
    for (int i = 0; i < kGridPoints; ++i)
        checkMatchesClosedForm(randomParams(rng));
}

} // namespace

static_assert(noexcept(isValid(TransformerSourceParams{})));
static_assert(noexcept(computeTheveninSource(TransformerSourceParams{})));

TEST_CASE("s1_source_branch: spec points, n = 1, Rt = 620 ohm", "[s1_source_branch]") {
    SECTION("600 ohm generator: spec section 4 S1 says about 305 ohm") {
        const TheveninSource got = computeTheveninSource(params(600.0, 1.0, 620.0));
        CHECK_THAT(got.seriesOhms, WithinRel(600.0 * 620.0 / 1220.0, kRelativeTolerance));
        CHECK_THAT(got.emfGain, WithinRel(620.0 / 1220.0, kRelativeTolerance));
        INFO("spec value is rounded to whole ohms");
        CHECK(std::abs(got.seriesOhms - 305.0) <= 0.5);
    }
    SECTION("0 ohm generator: ideal voltage source, unity gain") {
        const TheveninSource got = computeTheveninSource(params(0.0, 1.0, 620.0));
        CHECK(got.seriesOhms == 0.0);
        CHECK_THAT(got.emfGain, WithinRel(1.0, kRelativeTolerance));
    }
}

TEST_CASE("s1_source_branch: edge cases", "[s1_source_branch]") {
    SECTION("Rg = 0 gives exactly 0 ohm for any ratio and termination") {
        for (const double n : {1e-3, 0.5, 1.0, 3.0, 100.0})
            for (const double rt : {1e-3, 620.0, 1e9, kInf}) {
                INFO("n = " << n << ", Rt = " << rt);
                const TheveninSource got = computeTheveninSource(params(0.0, n, rt));
                CHECK(got.seriesOhms == 0.0);
                CHECK_THAT(got.emfGain, WithinRel(n, kRelativeTolerance));
            }
    }
    SECTION("Rt = +inf (unterminated): EMF x n behind n^2 x Rg") {
        const TheveninSource got = computeTheveninSource(params(600.0, 1.0, kInf));
        CHECK_THAT(got.emfGain, WithinRel(1.0, kRelativeTolerance));
        CHECK_THAT(got.seriesOhms, WithinRel(600.0, kRelativeTolerance));
        const TheveninSource stepUp = computeTheveninSource(params(150.0, 2.0, kInf));
        CHECK_THAT(stepUp.emfGain, WithinRel(2.0, kRelativeTolerance));
        CHECK_THAT(stepUp.seriesOhms, WithinRel(600.0, kRelativeTolerance));
    }
    SECTION("n != 1: hand-computed values") {
        const TheveninSource stepUp = computeTheveninSource(params(150.0, 2.0, 620.0));
        CHECK_THAT(stepUp.emfGain, WithinRel(2.0 * 620.0 / 1220.0, kRelativeTolerance));
        CHECK_THAT(stepUp.seriesOhms, WithinRel(600.0 * 620.0 / 1220.0, kRelativeTolerance));
        const TheveninSource stepDown = computeTheveninSource(params(600.0, 0.5, 620.0));
        CHECK_THAT(stepDown.emfGain, WithinRel(0.5 * 620.0 / 770.0, kRelativeTolerance));
        CHECK_THAT(stepDown.seriesOhms, WithinRel(150.0 * 620.0 / 770.0, kRelativeTolerance));
    }
    SECTION("range corners") {
        checkMatchesClosedForm(params(1e5, 100.0, 1e-3));
        checkMatchesClosedForm(params(1e5, 100.0, kInf));
        checkMatchesClosedForm(params(1e-3, 1e-3, 1e9));
    }
    SECTION("pure: same input, same output") {
        const TransformerSourceParams p = params(600.0, 1.0, 620.0);
        const TheveninSource a = computeTheveninSource(p);
        const TheveninSource b = computeTheveninSource(p);
        CHECK(a.emfGain == b.emfGain);
        CHECK(a.seriesOhms == b.seriesOhms);
    }
}

TEST_CASE("s1_source_branch: seeded random grid over the full ranges", "[s1_source_branch]") {
    SECTION("frozen grid") { checkRandomGrid(kFrozenGridSeed); }
    SECTION("per-run grid from the Catch2 seed") { checkRandomGrid(Catch::getSeed()); }
}

TEST_CASE("s1_source_branch: isValid accepts the documented ranges", "[s1_source_branch]") {
    CHECK(isValid(params(0.0, 1.0, 620.0)));
    CHECK(isValid(params(1e5, 1.0, 620.0)));
    CHECK(isValid(params(600.0, 100.0, 620.0)));
    CHECK(isValid(params(600.0, std::numeric_limits<double>::min(), 620.0)));
    CHECK(isValid(params(600.0, 1.0, kInf)));
    CHECK(isValid(params(600.0, 1.0, std::numeric_limits<double>::min())));
}

TEST_CASE("s1_source_branch: isValid rejects out-of-range and NaN inputs", "[s1_source_branch]") {
    const double justAbove1e5 = std::nextafter(1e5, kInf);
    const double justAbove100 = std::nextafter(100.0, kInf);
    for (const double rg : {-1e-12, -1.0, justAbove1e5, kInf, -kInf, kNaN}) {
        INFO("Rg = " << rg);
        CHECK_FALSE(isValid(params(rg, 1.0, 620.0)));
    }
    for (const double n : {0.0, -0.0, -1.0, justAbove100, kInf, -kInf, kNaN}) {
        INFO("n = " << n);
        CHECK_FALSE(isValid(params(600.0, n, 620.0)));
    }
    for (const double rt : {0.0, -0.0, -1.0, -kInf, kNaN}) {
        INFO("Rt = " << rt);
        CHECK_FALSE(isValid(params(600.0, 1.0, rt)));
    }
}
