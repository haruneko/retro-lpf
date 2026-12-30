#include "coeffs.h"

#include "tuning.h"

#include <algorithm>
#include <cmath>

namespace rlpf {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kTopHz = 40000.0;  // Cutoff のつまみの上端

}  // namespace

double resonanceLimitAt(double cutoffHz) noexcept {
    const double t = std::clamp(std::log2(cutoffHz / tuning::kResFadeLoHz) /
                                    std::log2(tuning::kResFadeHiHz / tuning::kResFadeLoHz),
                                0.0, 1.0);
    return 1.0 - t * t * (3.0 - 2.0 * t);
}

Coeffs makeCoeffs(int stages, double cutoffHz, double amount, double internalRate) noexcept {
    const double hz = std::min({cutoffHz, tuning::kOpenFromHz, tuning::kMaxRatio * internalRate});
    double g = std::tan(kPi * hz / internalRate);
    if (cutoffHz > tuning::kOpenFromHz) {
        // 開ける区間。1/g を直線で下げると、高域の落ちが一様に減る
        const double x =
            std::log2(cutoffHz / tuning::kOpenFromHz) / std::log2(kTopHz / tuning::kOpenFromHz);
        g = 1.0 / ((1.0 - x) / g + x / tuning::kOpenG);
    }

    // theta は 0 = 山なし、π/2 = 発振の境目。これで結ぶと、どの Slope でも効き方がそろう
    const double q = std::min(amount / tuning::kOscStart, 1.0);
    const double theta = kPi / 2.0 * (1.0 - std::pow(1.0 - q, tuning::kResCurve));
    double k = 0.0;
    if (stages == 2) {
        k = 2.0 - 2.0 * std::cos(theta);
    } else {
        const double shifted = std::sin(theta + kPi / stages);
        k = std::pow(std::sin(theta) / shifted, stages);
        g *= shifted / std::sin(kPi / stages);  // 山がいつも Cutoff に来るように
    }
    k *= 1.0 + tuning::kOscOver *
                   std::max(0.0, (amount - tuning::kOscStart) / (1.0 - tuning::kOscStart));
    return {g / (1.0 + g), k};
}

}  // namespace rlpf
