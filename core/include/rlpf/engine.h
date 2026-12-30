#pragma once

#include <memory>

#include "rlpf/params.h"

namespace rlpf {

// 音の計算のすべて。VST3 も Windows も知らない(DESIGN §1.1)。
class Engine {
public:
    static constexpr int kLatencySamples = 3;  // DESIGN §3.5

    // 入力が厳密に 0 になってから出力が厳密に 0 になるまでのサンプル数の上限。prepare の前でも呼べる。
    static int tailSamplesFor(double sampleRate) noexcept;

    Engine();
    ~Engine();
    Engine(const Engine&) = delete;
    Engine& operator=(const Engine&) = delete;

    // オーディオスレッド以外から呼ぶ。reset も済ませる。設定値は残す。
    // 有限で正の値でなければ 48000 とみなす。呼ぶ前の process は 48000 として動く。
    void prepare(double sampleRate);
    // フィルターと 2 倍の行き帰りの状態を 0 にし、動いている途中の値を目標に揃える。設定値は残す。
    // 次の process までに届いた setParam は、滑らかにせずすぐ効く。確保しない。
    void reset();

    // 以下はオーディオスレッドから呼ぶ。確保・ロック・例外なし。
    void setParam(ParamId id, double plain);  // clampPlain と同じ丸め。未知の ID は無視。次のサンプルから効く
    // 入力と出力は同じ場所でもよい。inL と inR が同じ場所でもよい。
    // 入力が nullptr のチャンネルは無音として扱う。outR が nullptr ならモノラル(左だけ処理)。
    // 渡された出力は必ず全部書く。
    void process(const float* inL, const float* inR, float* outL, float* outR, int numSamples);
    // 状態がすべて 0 で、入力が 0 のままなら出力が 0 だけになる状態か(DESIGN §5 の 7)。
    bool isSilent() const noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;  // 確保はコンストラクターだけ
};

}  // namespace rlpf
