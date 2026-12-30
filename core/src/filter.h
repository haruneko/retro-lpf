#pragma once

#include "coeffs.h"
#include "tuning.h"

namespace rlpf {

// 帰還の飽和。
inline double saturate(double x) noexcept {
    if (x >= 3.0) return 1.0;
    if (x <= -3.0) return -1.0;
    return x * (27.0 + x * x) / (27.0 + 9.0 * x * x);
}

// saturate の導関数。
inline double saturateSlope(double x) noexcept {
    if (x >= 3.0 || x <= -3.0) return 0.0;
    const double root = (9.0 - x * x) / (3.0 * (3.0 + x * x));
    return root * root;
}

struct Stages {
    double s[4] = {0, 0, 0, 0};
};

// 内部レートの 1 サンプル(DESIGN §3.4)。stages = 2 / 3 / 4。出力は stages 段目の出力。
// newtonSteps は試験が精度を比べるための口。製品のコードは既定値だけを使う。
inline double tick(Stages& st, int stages, double x, const Coeffs& c, int newtonSteps = 2) noexcept {
    constexpr double L = tuning::kSatLevel;
    const double G = c.G;
    const double b = 1.0 - G;

    // 帰還の量を、線形の解から始めて Newton で解く。u は 1 段目への入力
    double u = 0.0;
    if (stages == 2) {
        // 転置 Sallen-Key。帰還は 1 段目と 2 段目の差から
        const double a = c.k * G * b;
        const double c0 = G * b * x + b * b * st.s[0] - b * st.s[1];
        double d = c0 / (1.0 - a);
        for (int n = 0; n < newtonSteps; ++n) {
            const double z = d / L;
            d -= (d - a * L * saturate(z) - c0) / (1.0 - a * saturateSlope(z));
        }
        u = x + c.k * L * saturate(d / L);
    } else {
        // ラダー。帰還から入力を少し引いて、低域の痩せを補う
        double gain = 1.0;
        double sum = 0.0;
        for (int i = 0; i < stages; ++i) {
            gain *= G;
            sum = G * sum + b * st.s[i];
        }
        const double a = c.k * gain;
        const double c0 = gain * x + sum - tuning::kLowComp * x;
        double w = c0 / (1.0 + a);
        for (int n = 0; n < newtonSteps; ++n) {
            const double z = w / L;
            w -= (w + a * L * saturate(z) - c0) / (1.0 + a * saturateSlope(z));
        }
        u = x - c.k * L * saturate(w / L);
    }

    // 後ろの段も回し続ける。Slope を上げた時に、状態が今の音に合っているように
    double y = u;
    double out = 0.0;
    for (int i = 0; i < 4; ++i) {
        const double v = (y - st.s[i]) * G;
        y = v + st.s[i];
        st.s[i] = y + v;
        if (i == stages - 1) out = y;
    }
    return out;
}

}  // namespace rlpf
