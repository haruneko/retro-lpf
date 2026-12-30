#pragma once

#include "coeffs.h"

namespace rlpf {

// 帰還の飽和。|x| < 3: x(27 + x²)/(27 + 9x²)、ほかは ±1
inline double saturate(double x) noexcept;
// saturate の導関数。|x| < 3: ((9 - x²)/(3(3 + x²)))²、ほかは 0
inline double saturateSlope(double x) noexcept;

struct Stages {
    double s[4] = {0, 0, 0, 0};
};

// 内部レートの 1 サンプル(DESIGN §3.4)。stages = 2 / 3 / 4。出力は stages 段目の出力。
// newtonSteps は試験が精度を比べるための口。製品のコードは既定値だけを使う。
inline double tick(Stages& st, int stages, double x, const Coeffs& c, int newtonSteps = 2) noexcept;

// 仮。中身は段階 1+2 で作る。
inline double saturate(double) noexcept { return 0.0; }
inline double saturateSlope(double) noexcept { return 0.0; }
inline double tick(Stages&, int, double, const Coeffs&, int) noexcept { return 0.0; }

}  // namespace rlpf
