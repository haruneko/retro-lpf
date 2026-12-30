#pragma once

// 音を決める定数。ほかの場所に数値を直接書かない(DESIGN §3.7)。
// 公開後に変えると、既存の曲の音が変わる。
namespace rlpf::tuning {

// 耳で決める値
inline constexpr double kSatLevel = 2.8;         // 帰還の飽和の高さ L
inline constexpr double kOscOver = 0.0019;       // つまみ最大で、発振の境目を超える割合。0 なら発振しない
inline constexpr double kOscStart = 0.95;        // 発振が始まるつまみ位置
inline constexpr double kResCurve = 4.0;         // Resonance の効き方の曲線。大きいほど手前から効く
inline constexpr double kLowComp = 0.5;          // 低域の補償。0 = なし、1 = 痩せない
inline constexpr double kResFadeLoHz = 10000.0;  // Resonance の上限が下がり始める高さ
inline constexpr double kResFadeHiHz = 20000.0;  // Resonance の上限が 0 になる高さ
inline constexpr double kOpenG = 32.0;           // 全開の時の g
inline constexpr double kSmoothMs = 2.5;         // Cutoff の平滑(1 段あたり)
// Resonance の平滑(1 段あたり)。速すぎると、低い Cutoff で速く上げ下げした時に発振が育つ(DESIGN §5 の理由 1)
inline constexpr double kResSmoothMs = 10.0;
inline constexpr double kSlopeFadeMs = 60.0;     // Slope を混ぜる長さ。短いと、低い Cutoff での切り替えに「ボッ」が出る
inline constexpr double kIdleThreshold = 1e-4;   // これ以下を無音とみなす(-80 dBFS、山で判定)
inline constexpr double kIdleHoldSec = 1.0;      // 無音がこれだけ続いたら Resonance を緩める
inline constexpr double kIdleCut = 0.6;          // 緩める割合。kResCurve を上げたら、これも上げないと発振が消えない
inline constexpr double kIdleFadeMs = 300.0;     // 緩める速さ。速いと、止めた 1 秒後に余韻が急に切れる

// 耳で決めない値
inline constexpr double kOpenFromHz = 20000.0;  // ここから上は全開へ開ける区間
inline constexpr double kTailSec = 4.0;         // 入力が厳密に 0 になってから休むまで
inline constexpr double kHardLimit = 16.0;      // 入出力の絶対値の上限(+24 dBFS)
inline constexpr double kMaxRatio = 0.45;       // 低すぎるサンプルレートで tan が暴れないための歯止め

}  // namespace rlpf::tuning
