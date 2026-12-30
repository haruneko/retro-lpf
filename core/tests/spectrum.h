#pragma once

// 測定の小道具。テスト専用。

#include <cmath>
#include <cstddef>
#include <vector>

namespace spectrum {

constexpr double kPi = 3.14159265358979323846;

inline double toDb(double ratio) { return 20.0 * std::log10(ratio + 1e-30); }

// Hann 窓の 1 点 DFT。単一周波数の振幅(正弦波の山の高さ)。freq = 0 なら直流の大きさ。
// ほかの成分とは 2 ビン(1 ビン = sampleRate / 長さ)以上離す。差がビンの整数倍なら漏れは 0。
inline double amplitudeAt(const std::vector<double>& x, double freq, double sampleRate) {
    const double n = static_cast<double>(x.size());
    double re = 0.0, im = 0.0, sum = 0.0;
    for (std::size_t i = 0; i < x.size(); ++i) {
        const double t = static_cast<double>(i);
        const double w = 0.5 - 0.5 * std::cos(2.0 * kPi * t / n);
        const double a = 2.0 * kPi * freq / sampleRate * t;
        re += x[i] * w * std::cos(a);
        im -= x[i] * w * std::sin(a);
        sum += w;
    }
    return (freq == 0.0 ? 1.0 : 2.0) * std::hypot(re, im) / sum;
}

}  // namespace spectrum
