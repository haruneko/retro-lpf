#include "doctest.h"

#include "coeffs.h"
#include "spectrum.h"
#include "tuning.h"

#include <algorithm>
#include <cmath>

using namespace rlpf;

namespace {

constexpr double kRates[] = {44100, 48000, 88200, 96000, 176400, 192000};

double gOf(const Coeffs& c) { return c.G / (1.0 - c.G); }

}  // namespace

TEST_CASE("C1 coeffs: 発振の境目と、山なしの k") {
    const double k[] = {2.0, 8.0, 4.0};
    const double A[] = {1.0, std::sqrt(3.0), 1.0};
    const double g0 = std::tan(spectrum::kPi * 1000.0 / 96000.0);
    for (int stages = 2; stages <= 4; ++stages) {
        CAPTURE(stages);
        const Coeffs edge = makeCoeffs(stages, 1000.0, tuning::kOscStart, 96000.0);
        CHECK(std::fabs(edge.k - k[stages - 2]) < 1e-9);
        CHECK(std::fabs(g0 / gOf(edge) - A[stages - 2]) < 1e-9);
        const Coeffs flat = makeCoeffs(stages, 1000.0, 0.0, 96000.0);
        CHECK(flat.k == 0.0);  // 厳密に 0。Resonance 0 で歪まないための条件
        CHECK(std::fabs(gOf(flat) - g0) < 1e-9);
        // つまみ最大では、境目を kOscOver だけ超える
        const Coeffs top = makeCoeffs(stages, 1000.0, 1.0, 96000.0);
        CHECK(std::fabs(top.k - k[stages - 2] * (1.0 + tuning::kOscOver)) < 1e-9);
    }
}

TEST_CASE("C2 coeffs: 高い所での Resonance の上限") {
    for (double hz : {20.0, 1000.0, 9999.0, 10000.0}) CHECK(resonanceLimitAt(hz) == 1.0);
    for (double hz : {20000.0, 30000.0, 40000.0}) CHECK(resonanceLimitAt(hz) == 0.0);
    CHECK(std::fabs(resonanceLimitAt(10984.0) - 0.95) < 0.001);
    double before = 1.0;
    bool falls = true;
    for (double hz = 10010.0; hz <= 20000.0; hz += 10.0) {
        const double limit = resonanceLimitAt(hz);
        falls = falls && limit < before;
        before = limit;
    }
    CHECK(falls);
}

TEST_CASE("C3 coeffs: 20 kHz から上の開ける区間") {
    for (double rate : kRates) {
        for (int stages = 2; stages <= 4; ++stages) {
            CAPTURE(rate);
            CAPTURE(stages);
            const auto G = [&](double hz) { return makeCoeffs(stages, hz, 0.0, 2.0 * rate).G; };
            CHECK(std::fabs(G(40000.0) - 32.0 / 33.0) < 1e-9);
            CHECK(std::fabs(G(20000.0 + 1e-3) - G(20000.0 - 1e-3)) < 1e-6);
            bool rises = true;
            for (double hz = 20000.0; hz < 40000.0; hz += 10.0) rises = rises && G(hz + 10.0) > G(hz);
            CHECK(rises);
        }
    }
}

TEST_CASE("C4 coeffs: 全つまみの範囲で、係数が安全な範囲にある") {
    for (double rate : {8000.0, 11025.0, 16000.0, 22050.0, 32000.0, 44100.0, 48000.0, 96000.0, 192000.0}) {
        for (int stages = 2; stages <= 4; ++stages) {
            CAPTURE(rate);
            CAPTURE(stages);
            bool inRange = true;
            double worstLoop = 0.0;
            for (int i = 0; i <= 400; ++i) {
                const double hz = 20.0 * std::pow(2000.0, i / 400.0);
                for (int r = 0; r <= 100; ++r) {
                    const Coeffs c = makeCoeffs(stages, hz, r / 100.0, 2.0 * rate);
                    inRange = inRange && c.G > 0.0 && c.G < 1.0 && std::isfinite(c.k) && c.k >= 0.0;
                    worstLoop = std::max(worstLoop, c.k * c.G * (1.0 - c.G));
                }
            }
            CHECK(inRange);
            if (stages == 2) CHECK(worstLoop < 0.6);
        }
    }
}
