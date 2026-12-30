#pragma once

namespace rlpf {

// 2 倍の行き帰り(DESIGN §3.5)。上げ用と下げ用で 1 つずつ、チャンネルごとに持つ。
struct Halfband {
    void reset() noexcept;
    void up(double in, double& out0, double& out1) noexcept;  // 1 サンプル → 2 サンプル(out0 が先)
    double down(double in0, double in1) noexcept;             // 2 サンプル(in0 が先)→ 1 サンプル

private:
    double x_[8] = {}, y_[8] = {};
};

// 仮。中身は段階 1+2 で作る。
inline void Halfband::reset() noexcept {}
inline void Halfband::up(double, double& out0, double& out1) noexcept { out0 = out1 = 0.0; }
inline double Halfband::down(double, double) noexcept { return 0.0; }

}  // namespace rlpf
