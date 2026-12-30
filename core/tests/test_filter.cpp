#include "doctest.h"

#include "filter.h"
#include "spectrum.h"
#include "tuning.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <vector>

using namespace rlpf;

namespace {

constexpr double kInternalRate = 96000.0;

// 1 極を双一次変換した式から求めた、小信号の特性(DESIGN §3.4 の構造)
std::complex<double> expectedResponse(int stages, const Coeffs& c, double hz) {
    const double g = c.G / (1.0 - c.G);
    const std::complex<double> pole =
        1.0 / std::complex<double>(1.0, std::tan(spectrum::kPi * hz / kInternalRate) / g);
    if (stages == 2) return pole * pole / (1.0 - c.k * pole * (1.0 - pole));
    const std::complex<double> chain = std::pow(pole, stages);
    return chain * (1.0 + c.k * tuning::kLowComp) / (1.0 + c.k * chain);
}

std::complex<double> responseAt(const std::vector<double>& impulse, double hz) {
    const std::complex<double> step = std::polar(1.0, -2.0 * spectrum::kPi * hz / kInternalRate);
    std::complex<double> sum = 0.0, turn = 1.0;
    for (double v : impulse) {
        sum += v * turn;
        turn *= step;
    }
    return sum;
}

}  // namespace

TEST_CASE("F1 filter: 帰還の飽和と、その導関数") {
    CHECK(saturate(0.0) == 0.0);
    CHECK(std::fabs(saturateSlope(0.0) - 1.0) < 1e-6);
    for (double x : {3.0, 3.5, 100.0, 1e30}) {
        CHECK(saturate(x) == 1.0);
        CHECK(saturate(-x) == -1.0);
        CHECK(saturateSlope(x) == 0.0);
        CHECK(saturateSlope(-x) == 0.0);
    }
    constexpr double kStep = 1e-4;
    double worstOdd = 0.0, worstSlope = 0.0;
    bool rises = true;
    for (int i = -4000; i <= 4000; ++i) {
        const double x = i / 1000.0;
        worstOdd = std::max(worstOdd, std::fabs(saturate(x) + saturate(-x)));
        const double slope = (saturate(x + kStep) - saturate(x - kStep)) / (2.0 * kStep);
        worstSlope = std::max(worstSlope, std::fabs(slope - saturateSlope(x)));
        rises = rises && saturate(x + 1e-3) >= saturate(x);
    }
    CHECK(worstOdd < 1e-6);
    CHECK(worstSlope < 1e-6);
    CHECK(rises);
}

TEST_CASE("F2 filter: 小信号の周波数特性が式と一致する") {
    constexpr double kSmall = 1e-6;
    double worst = 0.0;
    int measured = 0;
    for (double fc : {100.0, 1000.0, 10000.0}) {
        for (int stages = 2; stages <= 4; ++stages) {
            for (double amount : {0.0, 0.5, 0.9}) {
                CAPTURE(fc);
                CAPTURE(stages);
                CAPTURE(amount);
                const Coeffs c = makeCoeffs(stages, fc, amount, kInternalRate);
                // 余韻が消えるまで。Resonance 90 % で、時定数は約 30 / fc 秒
                std::vector<double> impulse(static_cast<std::size_t>(kInternalRate * 700.0 / fc));
                Stages st;
                double in = kSmall;
                for (double& v : impulse) {
                    v = tick(st, stages, in, c) / kSmall;
                    in = 0.0;
                }
                double error = 0.0;
                for (double hz = 25.0; hz < 0.49 * kInternalRate; hz *= 1.3) {
                    const double want = spectrum::toDb(std::abs(expectedResponse(stages, c, hz)));
                    if (want < -80.0) continue;
                    ++measured;
                    const double got = spectrum::toDb(std::abs(responseAt(impulse, hz)));
                    error = std::max(error, std::fabs(got - want));
                }
                // 山の頂上も見る
                const double want = spectrum::toDb(std::abs(expectedResponse(stages, c, fc)));
                error = std::max(error, std::fabs(spectrum::toDb(std::abs(responseAt(impulse, fc))) - want));
                CHECK(error < 0.05);
                worst = std::max(worst, error);
            }
        }
    }
    CHECK(measured > 200);
    MESSAGE("F2 式との差の最悪 " << worst << " dB");
}

TEST_CASE("F3 filter: Newton 2 回で足りる") {
    double worst = 0.0;
    for (int stages = 2; stages <= 4; ++stages) {
        for (double fc : {1000.0, 5000.0, 20000.0}) {
            // 矩形波は、低め、Cutoff の 1/3(山に 3 次が当たる)、Cutoff と同じ高さ
            for (double hz : {110.0, fc / 3.0, fc}) {
                CAPTURE(stages);
                CAPTURE(fc);
                CAPTURE(hz);
                const Coeffs c = makeCoeffs(stages, fc, 0.9, kInternalRate);
                Stages two, many;
                double difference = 0.0, peak = 0.0;
                for (int i = 0; i < 48000; ++i) {
                    const double x = std::fmod(i * hz / kInternalRate, 1.0) < 0.5 ? 1.0 : -1.0;
                    const double exact = tick(many, stages, x, c, 40);
                    difference = std::max(difference, std::fabs(tick(two, stages, x, c) - exact));
                    peak = std::max(peak, std::fabs(exact));
                }
                CHECK(peak > 0.1);
                CHECK(spectrum::toDb(difference) < -100.0);
                worst = std::max(worst, difference);
            }
        }
    }
    MESSAGE("F3 差の最悪 " << spectrum::toDb(worst) << " dBFS");
}

TEST_CASE("F4 filter: k = 0 なら、帰還の無い計算とビット単位で一致する") {
    for (int stages = 2; stages <= 4; ++stages) {
        for (double fc : {100.0, 1000.0, 40000.0}) {
            CAPTURE(stages);
            CAPTURE(fc);
            const Coeffs c = makeCoeffs(stages, fc, 0.0, kInternalRate);
            REQUIRE(c.G > 0.0);
            Stages st;
            double s[4] = {};
            bool same = true;
            for (int i = 0; i < 20000; ++i) {
                const double x = 4.0 * std::sin(0.01 * i) + std::sin(1.7 * i);
                double y = x, want = 0.0;
                for (int n = 0; n < 4; ++n) {
                    const double v = (y - s[n]) * c.G;
                    y = v + s[n];
                    s[n] = y + v;
                    if (n == stages - 1) want = y;
                }
                same = same && tick(st, stages, x, c) == want;
            }
            // 使っていない後ろの段も回り続けている
            for (int n = 0; n < 4; ++n) same = same && st.s[n] == s[n];
            CHECK(same);
        }
    }
}
