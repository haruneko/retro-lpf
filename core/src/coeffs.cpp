#include "coeffs.h"

namespace rlpf {

// 仮。中身は段階 1+2 で作る。
double resonanceLimitAt(double) noexcept { return 0.0; }
Coeffs makeCoeffs(int, double, double, double) noexcept { return {0.0, 0.0}; }

}  // namespace rlpf
