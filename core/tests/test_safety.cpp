#include "doctest.h"

#include "rlpf/engine.h"
#include "signals.h"
#include "timing.h"
#include "tuning.h"

#include <cmath>
#include <cstddef>
#include <initializer_list>
#include <limits>
#include <string>
#include <vector>

// スピーカーと耳を守る約束の試験。番号は DESIGN §5 の表と §8 に対応する。

using namespace signals;
using rlpf::Engine;
using rlpf::ParamId;
using spectrum::toDb;

namespace {

constexpr double kRate = 48000.0;
constexpr double kQuiet = 3e-4;  // -70 dBFS。無音の時の絞りを働かせない大きさの雑音

// 発振の種。Cutoff と同じ高さの正弦を 200 サンプル、その後は雑音だけ
Signal oscillationInput(double fc, double rate, double seconds) {
    Signal in = noise(kQuiet, samplesFor(seconds, rate));
    const Signal seed = sine(0.5, fc, rate, 200);
    std::copy(seed.begin(), seed.end(), in.begin());
    return in;
}

// 発振させてから Resonance を resonance に置き、blockSeconds ごとに turn でつまみを動かす。
// その間の山を返す。発振しない高さへ下げた時は、余韻が落ち着く 1 秒を除く
template <typename Turn>
double peakWhileTurning(double fc, double resonance, double seconds, double blockSeconds, Turn turn) {
    Engine engine;
    start(engine, kRate, fc, 100, 0);
    run(engine, oscillationInput(fc, kRate, fc < 100.0 ? 10.0 : 3.0));
    engine.setParam(ParamId::Resonance, resonance);
    Random random(7);
    const std::size_t block = samplesFor(blockSeconds, kRate);
    double worst = 0.0;
    for (int i = 0; i < static_cast<int>(seconds / blockSeconds); ++i) {
        turn(engine, random);
        const double top = peak(run(engine, noise(kQuiet, block, static_cast<std::uint32_t>(i + 1))));
        if (resonance == 100.0 || i * blockSeconds >= 1.0) worst = std::max(worst, top);
    }
    return worst;
}

// ms ごとに Slope を order の順に切り替えながら通す
Samples runSwitching(Engine& engine, const Signal& in, const std::vector<int>& order, double ms) {
    Signal out(in.size());
    const std::size_t block = samplesFor(ms / 1000.0, kRate);
    for (std::size_t at = 0, i = 0; at < in.size(); at += block, ++i) {
        engine.setParam(ParamId::Slope, order[i % order.size()]);
        engine.process(&in[at], nullptr, &out[at], nullptr, static_cast<int>(std::min(block, in.size() - at)));
    }
    return Samples(out.begin(), out.end());
}

}  // namespace

TEST_CASE("S1 safety: 発振の山は -11 dBFS 以下") {
    double loudest = -999.0, quietest = 999.0;
    for (double rate : {44100.0, 48000.0, 96000.0}) {
        for (double fc : {100.0, 1000.0, 5000.0, 10000.0}) {
            for (int slope : {0, 1, 2}) {
                CAPTURE(rate);
                CAPTURE(fc);
                CAPTURE(slope);
                Engine engine;
                start(engine, rate, fc, 100, slope);
                const Samples out = run(engine, oscillationInput(fc, rate, 4.0));
                const double db = toDb(peak(out, samplesFor(3.0, rate)));
                CHECK(db <= -11.0);
                CHECK(db >= -14.0);  // 発振はする
                loudest = std::max(loudest, db);
                quietest = std::min(quietest, db);
            }
        }
    }
    MESSAGE("S1 発振の山 " << quietest << " 〜 " << loudest << " dBFS");
}

TEST_CASE("S1 safety: Cutoff と同じ高さの小さい音が混じっても、発振の山は -9.5 dBFS 以下") {
    // 境目を超える量が小さいので、小さい音にも後押しされて少し大きくなる
    double loudest = -999.0;
    for (int slope : {0, 1, 2}) {
        for (double shift : {0.9995, 0.99975, 1.0, 1.00025, 1.0005}) {
            Engine engine;
            start(engine, kRate, 1000, 100, slope);
            run(engine, sine(0.01, 1000, kRate, samplesFor(0.5, kRate)));
            const Samples out = run(engine, sine(std::pow(10.0, -70.0 / 20.0), 1000.0 * shift, kRate, samplesFor(12.0, kRate)));
            loudest = std::max(loudest, toDb(peak(out, samplesFor(4.0, kRate))));
        }
    }
    CHECK(loudest <= -9.5);
    CHECK(loudest >= -11.0);
    MESSAGE("S1 同じ高さの小さい音: " << loudest << " dBFS");
}

TEST_CASE("S1b safety: 発振させたままつまみを動かしても -11 dBFS を超えない") {
    const auto randomSlope = [](Engine& e, Random& r) { e.setParam(ParamId::Slope, r.below(3)); };
    for (double fc : {25.0, 100.0, 1000.0}) {
        CAPTURE(fc);
        for (double resonance : {80.0, 90.0, 94.0, 100.0}) {
            CAPTURE(resonance);
            const double db = toDb(peakWhileTurning(fc, resonance, 60.0, 0.05, randomSlope));
            CHECK(db <= -11.0);
            if (resonance == 100.0) CHECK(db >= -20.0);
            MESSAGE("S1b Slope の連打、fc " << fc << " Hz、Resonance " << resonance << " %: " << db << " dBFS");
        }
    }
    const double cutoff = toDb(peakWhileTurning(40.0, 100.0, 60.0, 0.05, [](Engine& e, Random& r) {
        e.setParam(ParamId::Cutoff, 20.0 * std::pow(4.0, r.unit()));
    }));
    CHECK(cutoff <= -11.0);
    CHECK(cutoff >= -20.0);
    MESSAGE("S1b Cutoff 20〜80 Hz: " << cutoff << " dBFS");
}

TEST_CASE("S1b safety: Slope を等間隔に切り替え続けても、静かな入力から育たない") {
    // 切り替えのたびに状態を写す作りだと、Cutoff の周期に合った間隔で膨らみが重なって育つ。
    // 60 ms より短い間隔では、混ぜ終わるのを待って次へ進む
    double worst = -999.0;
    for (double fc : {20.0, 25.0}) {
        for (double resonance : {59.9, 70.0, 79.9, 90.0, 94.0}) {
            for (double ms : {10.1, 12.5, 15.0, 61.0, 63.0, 70.0, 80.0, 88.0}) {
                for (const auto& order : {std::vector<int>{0, 1}, std::vector<int>{0, 1, 2, 1}}) {
                    CAPTURE(fc);
                    CAPTURE(resonance);
                    CAPTURE(ms);
                    CAPTURE(order.size());
                    Engine engine;
                    start(engine, kRate, fc, resonance, 0);
                    const double db = toDb(peak(runSwitching(engine, noise(kQuiet, samplesFor(5.0, kRate)), order, ms)));
                    CHECK(db <= -60.0);
                    worst = std::max(worst, db);
                }
            }
        }
    }
    MESSAGE("S1b 等間隔の切り替え: " << worst << " dBFS");
}

TEST_CASE("S1b safety: 発振中に Resonance を急に下げて Slope も切り替えても、一度 -9 dBFS まで") {
    // 帰還が弱まった瞬間、手前の段にたまっていた大きい振幅が一度だけ出てくる。切り替えなくても同じ大きさ
    double worst = -999.0;
    for (double fc : {20.0, 100.0}) {
        for (int from : {0, 1, 2}) {
            Engine engine;
            const Signal before = oscillationInput(fc, kRate, fc < 100.0 ? 8.0 : 3.0);
            for (int to : {0, 1, 2}) {
                for (double resonance : {0.0, 59.0, 70.0}) {
                    for (double delay : {0.003, 0.01, 0.1}) {
                        CAPTURE(fc);
                        CAPTURE(from);
                        CAPTURE(to);
                        CAPTURE(resonance);
                        CAPTURE(delay);
                        start(engine, kRate, fc, 100, from);
                        run(engine, before);
                        engine.setParam(ParamId::Resonance, resonance);
                        run(engine, noise(kQuiet, samplesFor(delay, kRate)));
                        engine.setParam(ParamId::Slope, to);
                        const double db = toDb(peak(run(engine, noise(kQuiet, samplesFor(0.5, kRate)))));
                        CHECK(db <= -9.0);
                        worst = std::max(worst, db);
                    }
                }
            }
        }
    }
    MESSAGE("S1b 余韻が残る間の切り替え: " << worst << " dBFS");
}

TEST_CASE("S1b safety: Resonance と Slope を合わせて素早く往復させても -11 dBFS を超えない") {
    // 受け入れのレビューが探し出した並び。状態を写していた時は -3.4 dBFS まで膨らんだ
    struct Step {
        double ms, cutoff, resonance;
        int slope;
    };
    const Step steps[] = {{149.11, 20, 100, 2},  {5.01, 20.2, 35.4, 2}, {0.56, 21.9, 3.7, 2},     {111.96, 20, 100, 1},
                          {3.92, 20, 14, 1},     {21.03, 20, 100, 0},   {140.27, 23.2, 95.7, 0},  {9.16, 20, 4.6, 0},
                          {0.37, 20.7, 4.7, 2},  {289.28, 24.8, 78.8, 0}, {4.83, 27.1, 22.8, 2},  {1.73, 23.2, 37.8, 2}};
    for (double rate : {44100.0, 48000.0}) {
        CAPTURE(rate);
        Engine engine;
        start(engine, rate, 20, 100, 2);
        run(engine, oscillationInput(20, rate, 14.0));
        double worst = 0.0;
        for (int round = 0; round < 10; ++round) {
            for (const Step& step : steps) {
                setKnobs(engine, step.cutoff, step.resonance, step.slope);
                worst = std::max(worst, peak(run(engine, noise(kQuiet, samplesFor(step.ms / 1000.0, rate)))));
            }
        }
        CHECK(toDb(worst) <= -11.0);
        MESSAGE("S1b 往復: " << toDb(worst) << " dBFS");
    }
}

TEST_CASE("S1b safety: Resonance だけを速く上げ下げし続けても、発振は育たない") {
    // 帰還の強さを周期に合わせて揺らすと、ブランコをこぐように振幅がたまる。Resonance の平滑が速すぎると
    // 20 Hz で 0 dBFS 近くまで育つ。1 組目は受け入れのレビューが見つけた最悪の並び
    struct Setting {
        double fc, highMs, lowMs;
    };
    std::vector<Setting> settings = {{20, 20.89, 7.19}};
    for (double fc : {20.0, 30.0, 40.0}) {
        for (double cycles : {0.4, 0.5, 0.56, 0.62, 1.0}) {
            for (double low : {0.15, 0.25, 0.4}) {
                const double ms = 1000.0 * cycles / fc;
                settings.push_back({fc, ms * (1.0 - low), ms * low});
            }
        }
    }
    double worst = -999.0;
    for (const Setting& setting : settings) {
        for (int slope : {1, 2}) {
            CAPTURE(setting.fc);
            CAPTURE(setting.highMs);
            CAPTURE(setting.lowMs);
            CAPTURE(slope);
            Engine engine;
            start(engine, kRate, setting.fc, 100, slope);
            // 種は小さく。大きいと、その余韻だけで長く -11 dBFS を超える
            run(engine, sine(0.012, setting.fc, kRate, samplesFor(10.0 / setting.fc, kRate)));
            double top = 0.0;
            for (double t = 0.0; t < 5.0; t += (setting.highMs + setting.lowMs) / 1000.0) {
                engine.setParam(ParamId::Resonance, 0);
                const double a = peak(run(engine, noise(kQuiet, samplesFor(setting.lowMs / 1000.0, kRate))));
                engine.setParam(ParamId::Resonance, 100);
                const double b = peak(run(engine, noise(kQuiet, samplesFor(setting.highMs / 1000.0, kRate))));
                top = std::max({top, a, b});
            }
            CHECK(toDb(top) <= -11.0);
            worst = std::max(worst, toDb(top));
        }
    }
    MESSAGE("S1b Resonance の往復: " << worst << " dBFS");
}

TEST_CASE("S1b safety: 発振中に Cutoff を急に飛ばしても、山は大きくならない") {
    double worst = -999.0;
    for (int slope : {0, 1, 2}) {
        Engine engine;
        start(engine, kRate, 20, 100, slope);
        run(engine, oscillationInput(20, kRate, 14.0));
        for (double to : {200.0, 5000.0, 20000.0, 40000.0}) {
            for (int phase = 0; phase < 12; ++phase) {
                CAPTURE(slope);
                CAPTURE(to);
                CAPTURE(phase);
                engine.setParam(ParamId::Cutoff, 20);
                run(engine, oscillationInput(20, kRate, 1.0 + phase / 240.0));
                // 種の余韻は 3 秒では減り切らないので、飛ばす直前と比べる
                const double before = toDb(peak(run(engine, noise(kQuiet, samplesFor(3.0, kRate))), samplesFor(2.9, kRate)));
                engine.setParam(ParamId::Cutoff, to);
                const double db = toDb(peak(run(engine, noise(kQuiet, samplesFor(0.05, kRate)))));
                CHECK(db <= std::max(-11.0, before + 0.1));
                worst = std::max(worst, db);
            }
        }
    }
    MESSAGE("S1b Cutoff の飛び: " << worst << " dBFS");
}

TEST_CASE("S2 safety: 聞こえにくい高さでは発振が続かない") {
    double worst = -999.0;
    for (double rate : {44100.0, 48000.0, 96000.0}) {
        for (double fc : {12500.0, 16000.0, 20000.0, 40000.0}) {
            for (int slope : {0, 1, 2}) {
                CAPTURE(rate);
                CAPTURE(fc);
                CAPTURE(slope);
                Engine engine;
                start(engine, rate, fc, 100, slope);
                Signal in = sine(0.5, std::min(fc, 20000.0), rate, 200);
                in.resize(samplesFor(2.5, rate));
                const Samples out = run(engine, in);
                CHECK(peak(out, 0, 400) > 0.01);  // 音は通っている
                // 1 秒で始まる無音の時の絞りに頼らず、その前に消えている
                const double db = toDb(peak(out, samplesFor(0.9, rate)));
                CHECK(db <= -120.0);
                worst = std::max(worst, db);
            }
        }
    }
    MESSAGE("S2 0.9 秒後の山の最悪 " << worst << " dBFS");
}

TEST_CASE("S3 safety: 発振だけの時、直流は出ない") {
    double worst = -999.0;
    for (double fc : {20.0, 100.0}) {
        for (int slope : {0, 1, 2}) {
            CAPTURE(fc);
            CAPTURE(slope);
            Engine engine;
            start(engine, kRate, fc, 100, slope);
            run(engine, sine(0.02, fc, kRate, samplesFor(1.0, kRate)));  // 発振は育つのが遅いので、先に鳴らしておく
            const Samples out = slice(run(engine, noise(kQuiet, samplesFor(13.0, kRate))), samplesFor(12.0, kRate));
            double sum = 0.0;
            for (double v : out) sum += v;
            const double top = peak(out);
            CHECK(toDb(top) >= -14.0);
            const double db = toDb(std::fabs(sum / static_cast<double>(out.size())) / top);
            CHECK(db <= -60.0);
            worst = std::max(worst, db);
        }
    }
    MESSAGE("S3 直流 ÷ 山の最悪 " << worst << " dB");
}

TEST_CASE("S4 safety: 音を止めたら発振も消える") {
    constexpr double kOn = 4.0;
    const std::size_t stop = samplesFor(kOn, kRate);
    const std::size_t tail = static_cast<std::size_t>(Engine::tailSamplesFor(kRate));
    REQUIRE(tail == samplesFor(4.0, kRate));
    double slowest = 0.0, dither = -999.0;
    for (double fc : {20.0, 100.0, 1000.0}) {
        for (double resonance : {94.0, 100.0}) {
            for (int slope : {0, 1, 2}) {
                CAPTURE(fc);
                CAPTURE(resonance);
                CAPTURE(slope);
                Signal in = square(0.9, fc, kRate, stop);
                in.resize(stop + samplesFor(5.0, kRate));

                // (a) 厳密な 0
                Engine engine;
                start(engine, kRate, fc, resonance, slope);
                const Samples out = run(engine, in);
                CHECK(peak(out, 0, stop) > 0.1);
                CHECK(toDb(peak(out, stop + samplesFor(3.0, kRate))) < -140.0);
                CHECK(peak(out, stop + tail) == 0.0);
                CHECK(engine.isSilent());
                std::size_t last = out.size();
                while (last > stop && std::fabs(out[last - 1]) < 1e-7) --last;
                slowest = std::max(slowest, static_cast<double>(last - stop) / kRate);

                // (b) 16 bit のディザー(山が ±2 段の三角分布)だけが残る
                Random random(5);
                for (std::size_t i = stop; i < in.size(); ++i) {
                    in[i] = static_cast<float>(2.0 * (random.unit() - random.unit()) / 32768.0);
                }
                start(engine, kRate, fc, resonance, slope);
                const double db = toDb(peak(run(engine, in), stop + samplesFor(4.0, kRate)));
                CHECK(db <= -75.0);
                CHECK_FALSE(engine.isSilent());
                dither = std::max(dither, db);
            }
        }
    }
    MESSAGE("S4 -140 dBFS を切るまで " << slowest << " 秒、ディザーだけの時の山 " << dither << " dBFS");
}

TEST_CASE("S4 safety: 音を止めた後に Slope を切り替え続けても発振は消える") {
    // 1 秒で始まる無音の時の絞りで Resonance が緩んだ後も、膨らませない
    struct Setting {
        double fc, ms;
    };
    for (const Setting& setting : {Setting{20.0, 12.67}, Setting{25.0, 10.1}}) {
        for (bool hasDither : {false, true}) {
            CAPTURE(setting.fc);
            CAPTURE(hasDither);
            Engine engine;
            start(engine, kRate, setting.fc, 100, 0);
            run(engine, square(0.9, setting.fc, kRate, samplesFor(4.0, kRate)));
            run(engine, Signal(samplesFor(1.1, kRate)));
            Signal in(samplesFor(5.0, kRate));
            Random random(5);
            if (hasDither) {
                for (float& v : in) v = static_cast<float>(2.0 * (random.unit() - random.unit()) / 32768.0);
            }
            const Samples out = runSwitching(engine, in, {0, 1}, setting.ms);
            // out の頭は、止めてから 1.1 秒後
            const double db = toDb(peak(out, samplesFor(1.9, kRate)));
            if (hasDither) {
                CHECK(toDb(peak(out, samplesFor(2.9, kRate))) <= -75.0);
            } else {
                CHECK(db < -140.0);
                CHECK(peak(out, samplesFor(2.9, kRate)) == 0.0);
                CHECK(engine.isSilent());
            }
            MESSAGE("S4 切り替え続けた時、" << setting.fc << " Hz、3 秒後から " << db << " dBFS");
        }
    }
}

TEST_CASE("S5 safety: つまみ固定なら、出力の山は入力の山 + 3.5 まで") {
    double worst = -999.0;
    for (double level : {0.01, 0.1, 0.25, 1.0}) {
        for (double fc : {100.0, 1000.0, 8000.0, 10000.0}) {
            const std::size_t n = samplesFor(fc < 1000.0 ? 1.5 : 0.4, kRate);
            const std::vector<Signal> inputs = {sine(level, fc, kRate, n), saw(level, fc / 3.0, kRate, n),
                                                square(level, fc, kRate, n), square(level, fc / 3.0, kRate, n),
                                                noise(level, n)};
            for (std::size_t kind = 0; kind < inputs.size(); ++kind) {
                for (double resonance : {50.0, 80.0, 94.0, 100.0}) {
                    for (int slope : {0, 1, 2}) {
                        CAPTURE(level);
                        CAPTURE(fc);
                        CAPTURE(kind);
                        CAPTURE(resonance);
                        CAPTURE(slope);
                        Engine engine;
                        start(engine, kRate, fc, resonance, slope);
                        const double top = peak(run(engine, inputs[kind]));
                        CHECK(top > 0.1 * level);
                        CHECK(top <= level + 3.5);
                        worst = std::max(worst, top - level);
                    }
                }
            }
        }
    }
    MESSAGE("S5 出力の山 - 入力の山の最悪 " << worst);
}

TEST_CASE("S5 safety: 高い矩形波が山の下に来る時も、入力の山 + 3.5 まで") {
    // 倍音の折り返しと山が重なり、一番大きくなる組み合わせ。帯域を絞った矩形波では起きない
    double worst = 0.0;
    for (double rate : {44100.0, 48000.0}) {
        for (double hz = 6500.0; hz < 8000.0; hz *= 1.004) {
            for (double ratio : {1.25, 1.3242, 1.4}) {
                for (int slope : {0, 1, 2}) {
                    Engine engine;
                    start(engine, rate, std::min(10000.0, hz * ratio), 100, slope);
                    worst = std::max(worst, peak(run(engine, square(1.0, hz, rate, samplesFor(0.2, rate)))) - 1.0);
                }
            }
        }
    }
    CHECK(worst <= 3.5);
    CHECK(worst > 2.0);
    MESSAGE("S5 高い矩形波: " << worst);
}

TEST_CASE("S5 safety: 一番大きくなるのは、入力が Cutoff の少し下に来る時。それでも入力の山 + 3.5 まで") {
    double worst = 0.0;
    for (double rate : {44100.0, 48000.0, 96000.0}) {
        for (double fc : {100.0, 1000.0, 4174.8, 8500.0}) {
            for (double ratio = 0.84; ratio < 0.93; ratio += 0.01) {
                for (double resonance : {80.0, 100.0}) {
                    for (int slope : {0, 1, 2}) {
                        Engine engine;
                        const std::size_t n = samplesFor(fc < 1000.0 ? 1.0 : 0.3, rate);
                        for (const Signal& in : {sine(1.0, fc * ratio, rate, n), square(1.0, fc * ratio, rate, n)}) {
                            start(engine, rate, fc, resonance, slope);
                            worst = std::max(worst, peak(run(engine, in)) - 1.0);
                        }
                    }
                }
            }
        }
    }
    CHECK(worst <= 3.5);
    CHECK(worst > 3.1);
    MESSAGE("S5 Cutoff の少し下: " << worst);
}

TEST_CASE("S6 safety: 決まった周期の往復でも、山は入力の 4 倍 + 2.0 まで") {
    // 受け入れのレビューが探し出した、余裕が一番小さい並び
    Engine engine;
    start(engine, 44100.0, 10457, 22.7, 0);
    const Signal in = square(0.2303, 10970.4, 44100.0, samplesFor(3.0, 44100.0));
    Signal out(in.size());
    bool isHigh = false;
    for (std::size_t at = 0; at < in.size(); isHigh = !isHigh) {
        if (isHigh) {
            setKnobs(engine, 11892.7, 100, 1);
        } else {
            setKnobs(engine, 10457, 22.7, 0);
        }
        const std::size_t n = std::min(in.size() - at, samplesFor(isHigh ? 0.01986 : 0.00303, 44100.0));
        engine.process(&in[at], nullptr, &out[at], nullptr, static_cast<int>(n));
        at += n;
    }
    const double top = peak(Samples(out.begin(), out.end()));
    CHECK(top <= 4.0 * 0.2303 + 2.0);
    CHECK(top > 2.0);
    MESSAGE("S6 決まった往復: " << top);
}

TEST_CASE("S6 safety: 全つまみを乱数で動かし続けても、山は入力の 4 倍 + 2.0 まで") {
    const std::size_t lengths[] = {32, 512, 4096};  // つまみを動かす間隔。長いと、着いた先の山まで育つ
    for (double rate : {44100.0, 96000.0}) {
        for (double level : {0.01, 0.25, 1.0, 4.0}) {
            CAPTURE(rate);
            CAPTURE(level);
            Engine engine;
            engine.prepare(rate);
            Random random(11);
            double worst = 0.0;
            for (std::size_t done = 0; done < samplesFor(30.0, rate);) {
                const double fc = 20.0 * std::pow(2000.0, random.unit());
                setKnobs(engine, fc, std::min(100.0, 130.0 * random.unit()), random.below(3));
                const std::size_t n = lengths[random.below(3)];
                const int kind = random.below(3);  // 白色雑音、±1 の 2 値、Cutoff と同じ高さの矩形波
                Signal in = kind == 2 ? square(level, std::min(fc, 20000.0), rate, n)
                                      : noise(level, n, static_cast<std::uint32_t>(done + 1));
                if (kind == 1) {
                    for (float& v : in) v = static_cast<float>(v < 0.0f ? -level : level);
                }
                worst = std::max(worst, peak(run(engine, in)));
                done += n;
            }
            CHECK(worst > level);
            CHECK(worst <= 4.0 * level + 2.0);
            CHECK(worst < 16.0);
            MESSAGE("S6 " << rate << " Hz、入力の山 " << level << ": 出力の山 " << worst);
        }
    }
}

TEST_CASE("S6 safety: 長く鳴り残る設定で Slope を連打しても、山は育たない") {
    double worst = -999.0;
    for (double level : {0.003, 0.01, 0.1, 1.0}) {
        for (double fc : {25.0, 100.0}) {
            for (double resonance : {70.0, 79.0, 90.0, 94.0, 100.0}) {
                for (double interval : {0.011, 0.05}) {
                    CAPTURE(level);
                    CAPTURE(fc);
                    CAPTURE(resonance);
                    CAPTURE(interval);
                    Engine engine;
                    start(engine, kRate, fc, resonance, 0);
                    Random random(5);
                    const std::size_t block = samplesFor(interval, kRate);
                    const Signal in = sine(level, fc, kRate, block * static_cast<std::size_t>(5.0 / interval));
                    Signal out(in.size());
                    for (std::size_t at = 0; at < in.size(); at += block) {
                        engine.setParam(ParamId::Slope, random.below(3));
                        engine.process(&in[at], nullptr, &out[at], nullptr, static_cast<int>(block));
                    }
                    const double top = peak(Samples(out.begin(), out.end()));
                    CHECK(top <= 4.0 * level + 2.0);
                    worst = std::max(worst, top - level);
                }
            }
        }
    }
    MESSAGE("S6 Slope の連打: 出力の山 - 入力の山の最悪 " << worst);
}

TEST_CASE("S7 safety: 無音から勝手に鳴らない") {
    Engine engine;
    bool isZero = true, isSilent = true;
    const auto feed = [&](std::size_t n) {
        const Signal zero(n);
        Signal left(n, 9.0f), right(n, 9.0f);
        engine.process(zero.data(), zero.data(), left.data(), right.data(), static_cast<int>(n));
        for (float v : left) isZero = isZero && v == 0.0f;
        for (float v : right) isZero = isZero && v == 0.0f;
        isSilent = isSilent && engine.isSilent();
    };
    for (double fc : {20.0, 1000.0, 10000.0, 20000.0, 40000.0}) {
        for (double resonance : {0.0, 50.0, 100.0}) {
            for (int slope : {0, 1, 2}) {
                engine.reset();
                setKnobs(engine, fc, resonance, slope);
                feed(4800);
            }
        }
    }
    Random random(3);
    for (int i = 0; i < 3000; ++i) {
        setKnobs(engine, 20.0 * std::pow(2000.0, random.unit()), 100.0 * random.unit(), random.below(3));
        feed(64);
    }
    CHECK(isZero);
    CHECK(isSilent);
}

TEST_CASE("S8a safety: 壊れた入力は、0 が来たのと同じ") {
    const float inf = std::numeric_limits<float>::infinity();
    const std::size_t at = 6000, n = 24000;
    for (float broken : {std::numeric_limits<float>::quiet_NaN(), inf, -inf, 1e30f, -17.0f}) {
        for (double fc : {20.0, 1000.0}) {
            for (double resonance : {0.0, 90.0}) {
                for (int slope : {0, 1, 2}) {
                    CAPTURE(broken);
                    CAPTURE(fc);
                    CAPTURE(resonance);
                    CAPTURE(slope);
                    Signal in = noise(0.5, n);
                    Engine engine;
                    start(engine, kRate, fc, resonance, slope);
                    in[at] = 0.0f;
                    const Samples want = run(engine, in);
                    REQUIRE(peak(want, at) > 0.001);
                    in[at] = broken;
                    start(engine, kRate, fc, resonance, slope);
                    CHECK(run(engine, in) == want);
                }
            }
        }
    }
}

TEST_CASE("S8a safety: +24 dBFS ちょうどまでは通し、出力は ±16 に丸める") {
    Engine engine;
    engine.prepare(kRate);
    CHECK(peak(run(engine, Signal(100, 16.0f))) > 15.0);

    // 全開の矩形波は、位相が回るので山が入力より高い。丸めなければ 16 を超える
    engine.reset();
    CHECK(peak(run(engine, square(16.0, 1000, kRate, 48000))) == 16.0);
}

TEST_CASE("S8b safety: 壊れた設定でも落ちず、出力は有限") {
    const double nan = std::numeric_limits<double>::quiet_NaN();
    const double inf = std::numeric_limits<double>::infinity();
    const Signal in = noise(0.5, 4800);
    for (double value : {nan, inf, -inf, 1e300, -1e300, 0.0}) {
        for (ParamId id : {ParamId::Cutoff, ParamId::Resonance, ParamId::Slope}) {
            CAPTURE(value);
            Engine engine;
            engine.setParam(id, value);
            CHECK(peak(run(engine, in)) < 16.0);
            engine.setParam(id, value);
            CHECK(peak(run(engine, in)) < 16.0);
        }
    }
    Engine engine;
    engine.setParam(static_cast<ParamId>(9999), 0.5);
    const Samples want = run(engine, in);
    for (double rate : {0.0, -44100.0, nan, inf}) {
        CAPTURE(rate);
        engine.prepare(rate);
        CHECK(run(engine, in) == want);  // 48 kHz とみなす
        CHECK(Engine::tailSamplesFor(rate) == 192000);
    }
    for (double rate : {1e-3, 1.0, 1e12, 1e300}) {
        CAPTURE(rate);
        engine.prepare(rate);
        CHECK(peak(run(engine, in)) <= 16.0);
        CHECK(Engine::tailSamplesFor(rate) > 0);
    }
}

TEST_CASE("S8c safety: ごく小さい入力が続いても重くならない") {
    constexpr int kBlock = 512;
    constexpr int kRepeat = 20;  // 割り込みに揺らされないよう、続けて測った一番速い物を使う
    // 音の後に level の直流を 10 秒流し、1 ブロックの時間を順に並べる
    const auto measure = [&](double fc, float level) {
        Engine engine;
        start(engine, kRate, fc, 90, 2);
        run(engine, noise(0.5, 48000));
        const Signal in(kBlock, level);
        Signal out(kBlock);
        std::vector<double> times;
        for (int i = 0; i < static_cast<int>(10.0 * kRate) / kBlock / kRepeat; ++i) {
            double best = HUGE_VAL;
            for (int n = 0; n < kRepeat; ++n) {
                const Stopwatch watch;
                engine.process(in.data(), nullptr, out.data(), nullptr, kBlock);
                best = std::min(best, watch.seconds());
            }
            times.push_back(best);
        }
        CHECK(peak(Samples(out.begin(), out.end())) <= 2.0 * level);
        return times;
    };
    for (double fc : {20.0, 40000.0}) {
        // 比べる相手は、極小値にならない小さい入力。無音の時の絞りが係数を作り直す手間は同じ
        const std::vector<double> normal = measure(fc, 1e-5f);
        for (float tiny : {1e-30f, 1e-40f, 0.0f}) {  // 0 では、余韻が極小値まで減っていく
            const std::vector<double> times = measure(fc, tiny);
            double worst = 0.0;
            for (std::size_t i = 0; i < times.size(); ++i) worst = std::max(worst, times[i] / normal[i]);
            CAPTURE(fc);
            CAPTURE(tiny);
            if (isTimingJudged()) CHECK(worst <= 1.5);
            MESSAGE("S8c fc " << fc << " Hz、入力 " << tiny << ": 通常の " << worst << " 倍");
        }
    }
}

TEST_CASE("S8c safety: 極小値の扱いを、ホストの設定に戻す") {
    volatile double smallest = std::numeric_limits<double>::min();
    REQUIRE(smallest / 2.0 != 0.0);
    Engine engine;
    run(engine, noise(0.5, 64));
    CHECK(smallest / 2.0 != 0.0);
}
