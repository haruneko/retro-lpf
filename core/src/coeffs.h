#pragma once

namespace rlpf {

struct Coeffs {
    double G;  // g / (1 + g)
    double k;  // 帰還量
};

// Cutoff が高い所での Resonance の上限(1〜0)。
double resonanceLimitAt(double cutoffHz) noexcept;

// つまみの値 → 係数(DESIGN §3.3)。stages は 2 / 3 / 4。
// amount は効かせる Resonance の量 ρ(0〜1)。internalRate はホストの 2 倍。
Coeffs makeCoeffs(int stages, double cutoffHz, double amount, double internalRate) noexcept;

}  // namespace rlpf
