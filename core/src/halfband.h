#pragma once

namespace rlpf {

// 2 倍の行き帰り(DESIGN §3.5)。上げ用と下げ用で 1 つずつ、チャンネルごとに持つ。
// 係数は HIIR(Laurent de Soras、WTFPL)の 8 係数のポリフェーズ IIR。
struct Halfband {
    void reset() noexcept { *this = Halfband{}; }

    // 1 サンプル → 2 サンプル(out0 が先)
    void up(double in, double& out0, double& out1) noexcept {
        out0 = out1 = in;
        run(out0, out1);
    }

    // 2 サンプル(in0 が先)→ 1 サンプル
    double down(double in0, double in1) noexcept {
        run(in1, in0);
        return 0.5 * (in1 + in0);
    }

private:
    static constexpr double kC[8] = {
        0.044076093956155402, 0.16209555156378622, 0.32057678606990592, 0.48526821501990786,
        0.63402005787429128,  0.75902855561016014, 0.86299283427175177, 0.9547836337311687};

    double allpass(int i, double v) noexcept {
        const double t = (v - y_[i]) * kC[i] + x_[i];
        x_[i] = v;
        y_[i] = t;
        return t;
    }

    // a は偶数番、b は奇数番の係数の列を通す
    void run(double& a, double& b) noexcept {
        for (int i = 0; i < 8; i += 2) {
            a = allpass(i, a);
            b = allpass(i + 1, b);
        }
    }

    double x_[8] = {}, y_[8] = {};
};

}  // namespace rlpf
