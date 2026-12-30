#include "doctest.h"

#include "halfband.h"
#include "spectrum.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <vector>

using namespace rlpf;

namespace {

// 行き帰りだけの、ホストのレートでの特性
std::complex<double> roundTripAt(double hz, double sampleRate) {
    Halfband up, down;
    std::complex<double> sum = 0.0;
    for (int i = 0; i < 2000; ++i) {
        double a = 0.0, b = 0.0;
        up.up(i == 0 ? 1.0 : 0.0, a, b);
        sum += down.down(a, b) * std::polar(1.0, -2.0 * spectrum::kPi * hz / sampleRate * i);
    }
    return sum;
}

}  // namespace

TEST_CASE("H1 halfband: 行き帰りだけなら平ら") {
    double worst = 0.0;
    for (double hz = 20.0; hz <= 20000.0; hz *= 1.05) {
        worst = std::max(worst, std::fabs(spectrum::toDb(std::abs(roundTripAt(hz, 44100.0)))));
    }
    worst = std::max(worst, std::fabs(spectrum::toDb(std::abs(roundTripAt(20000.0, 44100.0)))));
    CHECK(worst < 0.01);
}

TEST_CASE("H2 halfband: 下げる側の阻止") {
    double worst = 0.0;
    for (int step = 270; step <= 500; ++step) {
        const double w = 2.0 * spectrum::kPi * step / 1000.0;  // 内部レートでの角周波数
        Halfband re, im;  // cos と sin を通し、出力の絶対値を位相によらず測る
        double peak = 0.0;
        for (int i = 0; i < 3000; ++i) {
            const double t = 2.0 * i;
            const std::complex<double> out(re.down(std::cos(w * t), std::cos(w * (t + 1.0))),
                                           im.down(std::sin(w * t), std::sin(w * (t + 1.0))));
            if (i >= 2000) peak = std::max(peak, std::abs(out));
        }
        worst = std::max(worst, peak);
    }
    CHECK(worst > 0.0);
    CHECK(spectrum::toDb(worst) < -90.0);
    MESSAGE("H2 阻止の最悪 " << spectrum::toDb(worst) << " dB");
}

TEST_CASE("H3 halfband: 1 kHz の遅れが約 3 サンプル") {
    for (double rate : {44100.0, 48000.0, 96000.0}) {
        CAPTURE(rate);
        const double delay = -std::arg(roundTripAt(1000.0, rate)) / (2.0 * spectrum::kPi * 1000.0 / rate);
        CHECK(std::fabs(delay - 3.0) < 0.1);
        MESSAGE("H3 " << rate << " Hz: " << delay << " サンプル");
    }
}

TEST_CASE("halfband: reset で状態が 0 に戻る") {
    Halfband h;
    double a = 0.0, b = 0.0;
    for (int i = 0; i < 10; ++i) h.up(1.0, a, b);
    CHECK(a != 0.0);
    h.reset();
    h.up(0.0, a, b);
    CHECK(a == 0.0);
    CHECK(b == 0.0);
}
