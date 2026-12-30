#include "rlpf/engine.h"

#include <xmmintrin.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>

#include "coeffs.h"
#include "filter.h"
#include "halfband.h"
#include "tuning.h"

namespace rlpf {

namespace {

constexpr double kFallbackRate = 48000.0;

double usableRate(double sampleRate) noexcept {
    return std::isfinite(sampleRate) && sampleRate > 0.0 ? sampleRate : kFallbackRate;
}

// 1 サンプルで目標へ近づく割合。timeMs は時定数
double approachRate(double timeMs, double sampleRate) noexcept {
    return 1.0 - std::exp(-1.0 / (timeMs / 1000.0 * sampleRate));
}

// 極小値の計算は桁違いに遅いので、process の間だけ 0 とみなす。終わりでホストの設定に戻す。
class FlushDenormals {
public:
    FlushDenormals() noexcept : saved_(_mm_getcsr()) { _mm_setcsr(saved_ | 0x8040); }  // FTZ と DAZ
    ~FlushDenormals() { _mm_setcsr(saved_); }
    FlushDenormals(const FlushDenormals&) = delete;
    FlushDenormals& operator=(const FlushDenormals&) = delete;

private:
    unsigned int saved_;
};

// つまみの値の平滑。1 極を 2 段。
class Smoother {
public:
    explicit Smoother(double value) noexcept : target_(value) { snap(); }

    void setTarget(double value) noexcept { target_ = value; }
    void snap() noexcept { first_ = second_ = target_; }
    bool isMoving() const noexcept { return first_ != target_ || second_ != target_; }
    double value() const noexcept { return second_; }

    void next(double rate) noexcept {
        first_ += rate * (target_ - first_);
        second_ += rate * (first_ - second_);
        if (std::fabs(target_ - second_) < 1e-9) snap();
    }

private:
    double target_, first_ = 0.0, second_ = 0.0;
};

struct Channel {
    Stages current;   // 今の Slope 用
    Stages previous;  // 切り替える前の Slope 用
    Halfband up, down;
};

int stagesOf(double slope) noexcept { return 2 + static_cast<int>(slope); }

}  // namespace

// 手順の番号は DESIGN §3.6。
struct Engine::Impl {
    double sampleRate = kFallbackRate;
    double smoothRate = 0.0, resSmoothRate = 0.0, idleRate = 0.0, fadeStep = 0.0;

    Smoother cutoff{std::log2(findParam(ParamId::Cutoff)->defaultPlain)};         // log2(Hz)
    Smoother resonance{findParam(ParamId::Resonance)->defaultPlain / 100.0};      // 0〜1
    // 高い所の Resonance の上限。これも滑らかにしないと、Cutoff が飛んだ時に低音の音量が段になる
    Smoother limit{resonanceLimitAt(findParam(ParamId::Cutoff)->defaultPlain)};
    int targetStages = stagesOf(findParam(ParamId::Slope)->defaultPlain);
    int stages = targetStages, oldStages = targetStages;
    double fade = 1.0;  // Slope を混ぜる位置。1 なら混ぜ終わっている

    Coeffs coeffs{}, oldCoeffs{};
    bool isStale = true;  // 係数を作り直すか

    Channel channels[2];
    std::int64_t idleCount = 0;  // 無音とみなせる入力が続いた数
    std::int64_t zeroCount = 0;  // 厳密な 0 が続いた数
    double idleLevel = 0.0;      // 無音の時に Resonance を緩める度合い
    // 状態がすべて 0 で、入力も 0 のまま。この間のつまみは滑らかにせず、すぐ効かせる
    bool isSilent = true;

    void setRate(double rate) noexcept {
        sampleRate = usableRate(rate);
        smoothRate = approachRate(tuning::kSmoothMs, sampleRate);
        resSmoothRate = approachRate(tuning::kResSmoothMs, sampleRate);
        idleRate = approachRate(tuning::kIdleFadeMs, sampleRate);
        fadeStep = 1.0 / (tuning::kSlopeFadeMs / 1000.0 * sampleRate);
    }

    void snap() noexcept {
        cutoff.snap();
        resonance.snap();
        limit.snap();
        stages = oldStages = targetStages;
        fade = 1.0;
        isStale = true;
    }

    void clear() noexcept {
        for (Channel& c : channels) c = Channel{};
        idleCount = zeroCount = 0;
        idleLevel = 0.0;
        isSilent = true;
        snap();
    }

    // 手順 1 の後半: 無音を数える
    void watch(double peak) noexcept {
        if (peak <= tuning::kIdleThreshold) {
            ++idleCount;
        } else {
            idleCount = 0;
            isStale = isStale || idleLevel != 0.0;
            idleLevel = 0.0;  // すぐ戻す。休符明けの頭が痩せないように
        }
        if (peak == 0.0) {
            ++zeroCount;
        } else {
            zeroCount = 0;
            isSilent = false;
        }
    }

    // 手順 3〜6: つまみを進め、動いていれば係数を作り直す
    void advance(int numChannels) noexcept {
        if (cutoff.isMoving() || resonance.isMoving() || limit.isMoving()) {
            cutoff.next(smoothRate);
            resonance.next(resSmoothRate);
            limit.next(smoothRate);
            isStale = true;
        }
        if (fade >= 1.0 && targetStages != stages) {
            oldStages = stages;
            stages = targetStages;
            fade = 0.0;
            isStale = true;
            // 新しい側は 0 から始める。状態を写すと、切り替えるたびに振幅が膨らむ(DESIGN §5 の理由 1)
            for (int i = 0; i < numChannels; ++i) {
                channels[i].previous = channels[i].current;
                channels[i].current = Stages{};
            }
        }
        if (static_cast<double>(idleCount) > tuning::kIdleHoldSec * sampleRate) {
            const double before = idleLevel;
            idleLevel += idleRate * (1.0 - idleLevel);
            isStale = isStale || idleLevel != before;
        }
        if (!isStale) return;
        isStale = false;
        const double hz = std::exp2(cutoff.value());
        const double amount = std::min(resonance.value(), limit.value()) * (1.0 - tuning::kIdleCut * idleLevel);
        coeffs = makeCoeffs(stages, hz, amount, 2.0 * sampleRate);
        if (fade < 1.0) oldCoeffs = makeCoeffs(oldStages, hz, amount, 2.0 * sampleRate);
    }

    // 手順 7: 2 倍に上げ、フィルターを 2 回通し、半分に下げる。mix は新しい Slope の割合
    double filter(Channel& c, double in, bool isFading, double mix) noexcept {
        double x[2], y[2];
        c.up.up(in, x[0], x[1]);
        for (int i = 0; i < 2; ++i) {
            y[i] = tick(c.current, stages, x[i], coeffs);
            if (isFading) y[i] = mix * y[i] + (1.0 - mix) * tick(c.previous, oldStages, x[i], oldCoeffs);
        }
        return c.down.down(y[0], y[1]);
    }
};

int Engine::tailSamplesFor(double sampleRate) noexcept {
    return static_cast<int>(std::min(std::ceil(usableRate(sampleRate) * tuning::kTailSec),
                                     static_cast<double>(std::numeric_limits<int>::max())));
}

Engine::Engine() : impl_(std::make_unique<Impl>()) { prepare(kFallbackRate); }
Engine::~Engine() = default;

void Engine::prepare(double sampleRate) {
    impl_->setRate(sampleRate);
    reset();
}

void Engine::reset() { impl_->clear(); }

void Engine::setParam(ParamId id, double plain) {
    Impl& s = *impl_;
    const double value = clampPlain(id, plain);
    switch (id) {
        case ParamId::Cutoff:
            s.cutoff.setTarget(std::log2(value));
            s.limit.setTarget(resonanceLimitAt(value));
            break;
        case ParamId::Resonance: s.resonance.setTarget(value / 100.0); break;
        case ParamId::Slope: s.targetStages = stagesOf(value); break;
        default: return;
    }
    if (s.isSilent) s.snap();
}

void Engine::process(const float* inL, const float* inR, float* outL, float* outR, int numSamples) {
    const FlushDenormals flush;
    Impl& s = *impl_;
    const float* const in[2] = {inL, inR};
    float* const out[2] = {outL, outR};
    const int numChannels = outR ? 2 : 1;
    const double restAfter = tuning::kTailSec * s.sampleRate;
    bool isBroken = false;

    for (int i = 0; i < numSamples; ++i) {
        // 同じ場所でもよいように、左右とも読んでから書く。壊れた値は 0 とみなす
        double x[2] = {0.0, 0.0};
        double peak = 0.0;
        for (int c = 0; c < numChannels; ++c) {
            const double v = in[c] ? in[c][i] : 0.0;
            if (std::fabs(v) <= tuning::kHardLimit) x[c] = v;  // 非数は比較が偽になる
            peak = std::max(peak, std::fabs(x[c]));
        }
        s.watch(peak);
        if (s.isSilent) {
            for (int c = 0; c < numChannels; ++c) out[c][i] = 0.0f;
            continue;
        }

        const bool isFading = s.fade < 1.0 || s.targetStages != s.stages;
        s.advance(numChannels);
        double mix = 1.0;
        if (isFading) {
            s.fade = std::min(1.0, s.fade + s.fadeStep);
            mix = s.fade * s.fade * (3.0 - 2.0 * s.fade);
        }
        for (int c = 0; c < numChannels; ++c) {
            double y = s.filter(s.channels[c], x[c], isFading, mix);
            if (!std::isfinite(y)) {
                y = 0.0;
                isBroken = true;
            }
            out[c][i] = static_cast<float>(std::clamp(y, -tuning::kHardLimit, tuning::kHardLimit));
        }
        if (static_cast<double>(s.zeroCount) >= restAfter) s.clear();
    }
    if (isBroken) s.clear();
}

bool Engine::isSilent() const noexcept { return impl_->isSilent; }

}  // namespace rlpf
