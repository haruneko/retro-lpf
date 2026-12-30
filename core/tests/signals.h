#pragma once

// 試し音と、Engine に音を通す小道具。テスト専用。

#include "rlpf/engine.h"
#include "spectrum.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace signals {

using Signal = std::vector<float>;
using Samples = std::vector<double>;

// 秒 → サンプル数
inline std::size_t samplesFor(double seconds, double rate) {
    return static_cast<std::size_t>(std::llround(seconds * rate));
}

// 決まった種からの乱数。標準の分布はコンパイラーごとに違うので使わない。
class Random {
public:
    explicit Random(std::uint32_t seed) : state_(seed) {}
    // 0 以上 1 未満
    double unit() {
        state_ ^= state_ << 13;
        state_ ^= state_ >> 17;
        state_ ^= state_ << 5;
        return state_ / 4294967296.0;
    }
    double bipolar() { return 2.0 * unit() - 1.0; }
    int below(int n) { return static_cast<int>(unit() * n); }

private:
    std::uint32_t state_;  // 0 以外
};

inline Signal sine(double level, double hz, double rate, std::size_t n) {
    Signal s(n);
    for (std::size_t i = 0; i < n; ++i) {
        s[i] = static_cast<float>(level * std::sin(2.0 * spectrum::kPi * hz / rate * static_cast<double>(i)));
    }
    return s;
}

inline Signal square(double level, double hz, double rate, std::size_t n) {
    Signal s(n);
    for (std::size_t i = 0; i < n; ++i) {
        s[i] = static_cast<float>(std::fmod(static_cast<double>(i) * hz / rate, 1.0) < 0.5 ? level : -level);
    }
    return s;
}

inline Signal saw(double level, double hz, double rate, std::size_t n) {
    Signal s(n);
    for (std::size_t i = 0; i < n; ++i) {
        s[i] = static_cast<float>(level * (2.0 * std::fmod(static_cast<double>(i) * hz / rate, 1.0) - 1.0));
    }
    return s;
}

inline Signal noise(double level, std::size_t n, std::uint32_t seed = 1) {
    Random random(seed);
    Signal s(n);
    for (float& v : s) v = static_cast<float>(level * random.bipolar());
    return s;
}

// resonance は %、slope は 0 / 1 / 2
inline void setKnobs(rlpf::Engine& e, double cutoff, double resonance, int slope) {
    e.setParam(rlpf::ParamId::Cutoff, cutoff);
    e.setParam(rlpf::ParamId::Resonance, resonance);
    e.setParam(rlpf::ParamId::Slope, slope);
}

// reset の直後の形にして、つまみを置く(すぐ効く)
inline void start(rlpf::Engine& e, double rate, double cutoff, double resonance, int slope) {
    e.prepare(rate);
    setKnobs(e, cutoff, resonance, slope);
}

// モノラルで通す
inline Samples run(rlpf::Engine& e, const Signal& in) {
    Signal out(in.size());
    e.process(in.data(), nullptr, out.data(), nullptr, static_cast<int>(in.size()));
    return Samples(out.begin(), out.end());
}

// [from, to) の絶対値の最大。非数があれば無限大
inline double peak(const Samples& x, std::size_t from = 0, std::size_t to = SIZE_MAX) {
    double p = 0.0;
    for (std::size_t i = from; i < std::min(to, x.size()); ++i) {
        if (!std::isfinite(x[i])) return HUGE_VAL;
        p = std::max(p, std::fabs(x[i]));
    }
    return p;
}

inline Samples slice(const Samples& x, std::size_t from, std::size_t to = SIZE_MAX) {
    return Samples(x.begin() + static_cast<std::ptrdiff_t>(from),
                   x.begin() + static_cast<std::ptrdiff_t>(std::min(to, x.size())));
}

// 2 次のバターワースのハイパス(4 kHz)を 2 回。4 kHz より上の山を測るため
inline Samples above4k(Samples x, double rate) {
    const double g = std::tan(spectrum::kPi * 4000.0 / rate);
    const double r = std::sqrt(2.0);
    const double h = 1.0 / (1.0 + r * g + g * g);
    for (int pass = 0; pass < 2; ++pass) {
        double band = 0.0, low = 0.0;
        for (double& v : x) {
            const double high = (v - (r + g) * band - low) * h;
            const double b = g * high + band;
            const double l = g * b + low;
            band = g * high + b;
            low = g * b + l;
            v = high;
        }
    }
    return x;
}

}  // namespace signals
