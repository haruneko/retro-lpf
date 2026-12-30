#include "doctest.h"

#include "alloc_counter.h"
#include "rlpf/engine.h"
#include "signals.h"
#include "timing.h"

#include <cmath>
#include <complex>
#include <cstddef>
#include <initializer_list>
#include <vector>

// 音と道具としての要求の試験。番号は DESIGN §8。

using namespace signals;
using rlpf::Engine;
using rlpf::ParamId;
using spectrum::amplitudeAt;
using spectrum::toDb;

namespace {

constexpr double kRate = 48000.0;
constexpr double kSmall = 1e-4;  // -80 dBFS

// 正弦を通した時の倍率(dB)。落ち着くまでの skip 秒は測らない
double gainDb(Engine& e, double level, double hz, double rate, double skip, double seconds) {
    const Samples out = run(e, sine(level, hz, rate, samplesFor(skip + seconds, rate)));
    return toDb(amplitudeAt(slice(out, samplesFor(skip, rate)), hz, rate) / level);
}

// 小信号のインパルス応答と、そこから求めた倍率。細かい刻みで山を探すため。
// 無音の時の絞りが働く前(1 秒以内)に終える
Samples smallImpulse(double rate, double cutoff, double resonance, int slope) {
    Engine engine;
    start(engine, rate, cutoff, resonance, slope);
    Signal in(samplesFor(0.6, rate));
    in[0] = static_cast<float>(kSmall);
    return run(engine, in);
}

double gainAt(const Samples& impulse, double hz, double rate) {
    const std::complex<double> step = std::polar(1.0, -2.0 * spectrum::kPi * hz / rate);
    std::complex<double> sum = 0.0, turn = 1.0;
    for (double v : impulse) {
        sum += v * turn;
        turn *= step;
    }
    return toDb(std::abs(sum) / kSmall);
}

struct Peak {
    double hz;
    double db;  // 100 Hz に対する高さ
};

// 1 kHz の Cutoff の山を、0.1 % 刻みで探す
Peak findPeak(double rate, double resonance, int slope) {
    const Samples impulse = smallImpulse(rate, 1000, resonance, slope);
    Peak best{0.0, -999.0};
    for (double hz = 700.0; hz <= 1300.0; hz *= 1.001) {
        const double db = gainAt(impulse, hz, rate);
        if (db > best.db) best = {hz, db};
    }
    best.db -= gainAt(impulse, 100.0, rate);
    return best;
}

// 2〜9 次の合計 ÷ 基音(dB)。ナイキストより上の次数は数えない
double distortionDb(double level, double hz, double cutoff, double resonance, int slope) {
    Engine engine;
    start(engine, kRate, cutoff, resonance, slope);
    const Samples out = slice(run(engine, sine(level, hz, kRate, samplesFor(3.0, kRate))), samplesFor(2.0, kRate));
    double power = 0.0;
    for (int n = 2; n <= 9 && n * hz < kRate / 2.0; ++n) {
        const double a = amplitudeAt(out, n * hz, kRate);
        power += a * a;
    }
    return toDb(std::sqrt(power) / amplitudeAt(out, hz, kRate));
}

struct Knobs {
    double cutoff, resonance;
    int slope;
};

// 0 dBFS、200 Hz の正弦の途中でつまみを飛ばした時の、4 kHz より上の山(dB)。8 位相の最悪。
// between を渡すと、混ぜている最中(3 ms 後)にそこを経由する。
// 続いている発振が漏れて混ざる時は、highPasses を増やして除く
double jumpDb(const Knobs& from, const Knobs& to, const Knobs* between = nullptr, int highPasses = 1) {
    double worst = 0.0;
    for (int phase = 0; phase < 8; ++phase) {
        Engine engine;
        start(engine, kRate, from.cutoff, from.resonance, from.slope);
        const Signal in = sine(1.0, 200.0, kRate, 34000);
        Signal out(in.size());
        std::size_t at = 24000 + static_cast<std::size_t>(phase) * 30;
        const std::size_t first = at;
        engine.process(in.data(), nullptr, out.data(), nullptr, static_cast<int>(at));
        if (between) {
            setKnobs(engine, between->cutoff, between->resonance, between->slope);
            engine.process(&in[at], nullptr, &out[at], nullptr, 144);
            at += 144;
        }
        setKnobs(engine, to.cutoff, to.resonance, to.slope);
        engine.process(&in[at], nullptr, &out[at], nullptr, static_cast<int>(in.size() - at));
        Samples high(out.begin(), out.end());
        for (int i = 0; i < highPasses; ++i) high = above4k(high, kRate);
        worst = std::max(worst, peak(high, first - 10));
    }
    return toDb(worst);
}

}  // namespace

TEST_CASE("E1 engine: 傾きが -12 / -18 / -24 dB") {
    for (int slope : {0, 1, 2}) {
        CAPTURE(slope);
        const Samples impulse = smallImpulse(kRate, 500, 0, slope);
        const double fall = gainAt(impulse, 4000, kRate) - gainAt(impulse, 8000, kRate);
        CHECK(std::fabs(fall - (12.0 + 6.0 * slope)) < 1.0);
        MESSAGE("E1 4 → 8 kHz の落ち " << fall << " dB");
    }
}

TEST_CASE("E2 engine: どの Slope でも Resonance の効き方がそろう") {
    for (double resonance : {30.0, 50.0, 73.0}) {
        CAPTURE(resonance);
        double low = 999.0, high = -999.0;
        for (int slope : {0, 1, 2}) {
            CAPTURE(slope);
            const Peak p = findPeak(kRate, resonance, slope);
            CHECK(p.db > 2.0);
            if (resonance >= 50.0) CHECK(std::fabs(p.hz / 1000.0 - 1.0) < 0.03);
            low = std::min(low, p.db);
            high = std::max(high, p.db);
            MESSAGE("E2 Resonance " << resonance << " %、Slope " << slope << ": " << p.db << " dB、" << p.hz << " Hz");
        }
        CHECK(high - low < 1.5);
    }
}

TEST_CASE("E2 engine: 中くらいの Resonance は、10 kHz を超えても上限に当たるまで痩せない") {
    for (int slope : {0, 1, 2}) {
        CAPTURE(slope);
        const double at10k = gainAt(smallImpulse(kRate, 10000, 70, slope), 10000, kRate);
        const double at12k = gainAt(smallImpulse(kRate, 12000, 70, slope), 12000, kRate);
        CHECK(std::fabs(at12k - at10k) < 0.3);
        MESSAGE("E2 Cutoff の高さの倍率 10 kHz " << at10k << " dB、12 kHz " << at12k << " dB");
    }
}

TEST_CASE("E3 engine: Resonance を上げても低音が痩せすぎない") {
    for (int slope : {0, 1, 2}) {
        CAPTURE(slope);
        Engine engine;
        start(engine, kRate, 1000, 100, slope);
        const double db = gainDb(engine, 0.25, 94.0, kRate, 1.0, 1.0);
        if (slope == 0) CHECK(std::fabs(db) < 0.2);
        else CHECK(db > -5.5);
        MESSAGE("E3 94 Hz の通過ゲイン " << db << " dB");
    }
}

TEST_CASE("E4 engine: 低音が濁らない") {
    const double fullScale[] = {-65.0, -55.0, -50.0};
    const double normal[] = {-90.0, -78.0, -73.0};
    for (int slope : {0, 1, 2}) {
        double worstFull = -999.0, worstNormal = -999.0;
        for (double resonance : {50.0, 80.0, 94.0}) {
            worstFull = std::max(worstFull, distortionDb(1.0, 94.0, 1000, resonance, slope));
            worstNormal = std::max(worstNormal, distortionDb(0.25, 94.0, 1000, resonance, slope));
        }
        CAPTURE(slope);
        CHECK(worstFull < fullScale[slope]);
        CHECK(worstNormal < normal[slope]);
        MESSAGE("E4 0 dBFS " << worstFull << " dB、-12 dBFS " << worstNormal << " dB");
    }
}

TEST_CASE("E5 engine: Resonance 0 では歪まない") {
    double worst = -999.0;
    for (double level : {1.0, 4.0}) {
        for (double hz : {94.0, 5000.0}) {
            for (int slope : {0, 1, 2}) {
                worst = std::max(worst, distortionDb(level, hz, 1000, 0, slope));
            }
        }
    }
    CHECK(worst < -120.0);
    MESSAGE("E5 歪みの最悪 " << worst << " dB");
}

TEST_CASE("E6 engine: Cutoff 全開なら素通し") {
    double worst = 0.0;
    for (double rate : {44100.0, 48000.0, 96000.0}) {
        for (double resonance : {0.0, 100.0}) {
            for (int slope : {0, 1, 2}) {
                for (double level : {0.5, 4.0}) {
                    for (double hz : {20.0, 100.0, 1000.0, 5000.0, 10000.0, 16000.0, 20000.0}) {
                        CAPTURE(rate);
                        CAPTURE(resonance);
                        CAPTURE(slope);
                        CAPTURE(level);
                        CAPTURE(hz);
                        Engine engine;
                        start(engine, rate, 40000, resonance, slope);
                        const double db = gainDb(engine, level, hz, rate, 0.1, 0.2);
                        CHECK(std::fabs(db) < 0.05);
                        worst = std::max(worst, std::fabs(db));
                    }
                }
            }
        }
    }
    MESSAGE("E6 素通しからのずれの最悪 " << worst << " dB");
}

TEST_CASE("E7 engine: 初期値のままなら素通し") {
    for (double hz : {20.0, 1000.0, 20000.0}) {
        CAPTURE(hz);
        Engine engine;  // prepare も呼ばない。48 kHz として動く
        CHECK(std::fabs(gainDb(engine, 0.5, hz, kRate, 0.1, 0.2)) < 0.05);
    }
}

TEST_CASE("E8 engine: 発振の音程が Cutoff と合う") {
    double worst = 0.0;
    for (double rate : {44100.0, 48000.0, 96000.0}) {
        for (double fc : {100.0, 1000.0, 5000.0, 10000.0}) {
            for (int slope : {0, 1, 2}) {
                CAPTURE(rate);
                CAPTURE(fc);
                CAPTURE(slope);
                Engine engine;
                start(engine, rate, fc, 100, slope);
                Signal in = noise(3e-4, samplesFor(4.0, rate));
                const Signal seed = sine(0.5, fc, rate, 200);
                std::copy(seed.begin(), seed.end(), in.begin());
                const Samples out = run(engine, in);
                // 上向きに 0 を横切る時刻の、最初と最後から求める
                double first = -1.0, last = -1.0;
                int periods = -1;
                for (std::size_t i = samplesFor(3.0, rate); i < out.size(); ++i) {
                    if (out[i - 1] >= 0.0 || out[i] < 0.0) continue;
                    last = static_cast<double>(i) - out[i] / (out[i] - out[i - 1]);
                    if (first < 0.0) first = last;
                    ++periods;
                }
                REQUIRE(periods > 90);
                const double cents = 1200.0 * std::log2(periods * rate / (last - first) / fc);
                CHECK(std::fabs(cents) < 3.0);
                worst = std::max(worst, std::fabs(cents));
            }
        }
    }
    MESSAGE("E8 音程のずれの最悪 " << worst << " セント");
}

TEST_CASE("E9 engine: Cutoff と山の高さがサンプルレートで変わらない") {
    for (int slope : {0, 1, 2}) {
        const Peak want = findPeak(48000.0, 47, slope);
        for (double rate : {44100.0, 96000.0}) {
            CAPTURE(slope);
            CAPTURE(rate);
            const Peak p = findPeak(rate, 47, slope);
            CHECK(std::fabs(p.hz / want.hz - 1.0) < 0.01);
            CHECK(std::fabs(p.db - want.db) < 0.3);
            MESSAGE("E9 Slope " << slope << "、" << rate << " Hz: 位置 " << 100.0 * (p.hz / want.hz - 1.0)
                                << " %、高さ " << p.db - want.db << " dB");
        }
    }
}

TEST_CASE("E10 engine: 折り返しが少ない") {
    struct Limit {
        double rate, cutoff, db;
    };
    for (const Limit& limit : {Limit{48000, 2000, -85}, Limit{48000, 10000, -55}, Limit{44100, 2000, -60},
                               Limit{44100, 8000, -36}, Limit{44100, 10000, -45}}) {
        // 倍音がホストのナイキストまでのノコギリ波。1 秒でちょうど繰り返す
        const std::size_t second = samplesFor(1.0, limit.rate);
        Signal in(2 * second);
        for (std::size_t i = 0; i < in.size(); ++i) {
            double v = 0.0;
            for (int n = 1; n * 1100.0 < limit.rate / 2.0; ++n) {
                v += std::sin(2.0 * spectrum::kPi * n * 1100.0 / limit.rate * static_cast<double>(i % second)) / n;
            }
            in[i] = static_cast<float>(2.0 / spectrum::kPi * v);
        }
        double worst = -999.0;
        for (int slope : {0, 1, 2}) {
            Engine engine;
            start(engine, limit.rate, limit.cutoff, 90, slope);
            const Samples out = slice(run(engine, in), second);
            double folded = 0.0, all = 0.0;
            for (int hz = 100; hz <= 20000; hz += 100) {
                const double a = amplitudeAt(out, hz, limit.rate);
                all += a * a;
                if (hz % 1100 != 0) folded += a * a;
            }
            worst = std::max(worst, toDb(std::sqrt(folded / all)));
        }
        CAPTURE(limit.rate);
        CAPTURE(limit.cutoff);
        CHECK(worst < limit.db);
        MESSAGE("E10 " << limit.rate << " Hz、Cutoff " << limit.cutoff << " Hz: " << worst << " dB");
    }
}

TEST_CASE("E11 engine: Cutoff が飛んでもプチッといわない") {
    double resonant = -999.0, open = -999.0;
    for (int slope : {0, 1, 2}) {
        resonant = std::max({resonant, jumpDb({200, 30, slope}, {4000, 30, slope}),
                             jumpDb({4000, 30, slope}, {200, 30, slope})});
        open = std::max({open, jumpDb({200, 0, slope}, {40000, 0, slope}),
                         jumpDb({40000, 0, slope}, {200, 0, slope})});
    }
    CHECK(resonant < -70.0);
    CHECK(open < -75.0);
    MESSAGE("E11 (a) " << resonant << " dB、(b) " << open << " dB");
}

TEST_CASE("E11 engine: 全開をまたいで Cutoff が飛んでも、低音の音量が段にならない") {
    // Resonance の上限は 10〜20 kHz で変わる。飛びはそこを一瞬で通るので、上限も滑らかでなければ段になる
    double worst = -999.0;
    for (int slope : {0, 1, 2}) {
        for (double resonance : {16.5, 30.0}) {
            for (double fc : {200.0, 1000.0, 4000.0}) {
                CAPTURE(slope);
                CAPTURE(resonance);
                CAPTURE(fc);
                const double down = jumpDb({40000, resonance, slope}, {fc, resonance, slope});
                const double up = jumpDb({fc, resonance, slope}, {40000, resonance, slope});
                CHECK(down < -55.0);
                CHECK(up < -55.0);
                worst = std::max({worst, down, up});
                MESSAGE("E11 全開 → " << fc << " Hz: " << down << " dB、逆 " << up << " dB");
            }
        }
    }
    MESSAGE("E11 (c) " << worst << " dB");
}

TEST_CASE("E11 engine: Resonance が強い時に Cutoff が飛んだ時の段は、決めた大きさまで") {
    // 山が強いと、飛んだ先で山が鳴り出す音そのものが段に聞こえる。消せないので、今より大きくならないことだけを守る
    double inside = -999.0, open = -999.0;
    for (int slope : {0, 1, 2}) {
        inside = std::max({inside, jumpDb({200, 50, slope}, {4000, 50, slope}),
                           jumpDb({4000, 50, slope}, {200, 50, slope})});
        for (double fc : {200.0, 1000.0, 4000.0}) {
            open = std::max({open, jumpDb({40000, 50, slope}, {fc, 50, slope}),
                             jumpDb({fc, 50, slope}, {40000, 50, slope})});
        }
    }
    CHECK(inside < -40.0);
    CHECK(open < -20.0);
    MESSAGE("E11 (d) Resonance 50 %: " << inside << " dB、全開をまたぐと " << open << " dB");
}

TEST_CASE("E12 engine: Resonance が飛んでもプチッといわない") {
    double worst = -999.0;
    for (int slope : {0, 1, 2}) {
        worst = std::max({worst, jumpDb({1000, 0, slope}, {1000, 100, slope}, nullptr, 3),
                          jumpDb({1000, 100, slope}, {1000, 0, slope}, nullptr, 3)});
    }
    CHECK(worst < -105.0);
    MESSAGE("E12 " << worst << " dB");
}

TEST_CASE("E13 engine: Slope を切り替えてもプチッといわない") {
    for (double resonance : {0.0, 50.0, 90.0}) {
        double worst = -999.0;
        for (int from : {0, 1, 2}) {
            for (int to : {0, 1, 2}) {
                if (from != to) worst = std::max(worst, jumpDb({1000, resonance, from}, {1000, resonance, to}));
            }
        }
        CAPTURE(resonance);
        CHECK(worst < (resonance > 50.0 ? -58.0 : -90.0));
        MESSAGE("E13 Resonance " << resonance << " %: " << worst << " dB");
    }
}

TEST_CASE("E13 engine: 高い Cutoff と Resonance で Slope を切り替えても、鳴りが目立たない") {
    double worst = -999.0;
    for (int from : {0, 1, 2}) {
        for (int to : {0, 1, 2}) {
            if (from != to) worst = std::max(worst, jumpDb({8000, 73, from}, {8000, 73, to}));
        }
    }
    CHECK(worst < -40.0);
    MESSAGE("E13 Cutoff 8 kHz、Resonance 73 %: " << worst << " dB");
}

TEST_CASE("E13 engine: Resonance が強い時の Slope の切り替えの鳴りは、決めた大きさまで") {
    // 新しい側の山が鳴り出す音で、消せない。今より大きくならないことだけを守る
    double worst = -999.0;
    for (int from : {0, 1, 2}) {
        for (int to : {0, 1, 2}) {
            if (from != to) worst = std::max(worst, jumpDb({8000, 90, from}, {8000, 90, to}));
        }
    }
    CHECK(worst < -14.0);
    MESSAGE("E13 Cutoff 8 kHz、Resonance 90 %: " << worst << " dB");
}

TEST_CASE("E21 engine: 音を止めた 1 秒後に、余韻が急に切れない") {
    Engine engine;
    start(engine, kRate, 440, 90, 1);
    run(engine, sine(0.25, 440, kRate, samplesFor(1.0, kRate)));
    const Samples out = run(engine, Signal(samplesFor(1.6, kRate)));
    const auto levelAt = [&](double t) { return toDb(peak(slice(out, samplesFor(t, kRate)), 0, samplesFor(0.02, kRate))); };
    const double fall = levelAt(0.98) - levelAt(1.08);
    CHECK(fall < 25.0);
    MESSAGE("E21 1 秒をまたぐ 0.1 秒で " << fall << " dB 下がる。1.3 秒では " << levelAt(1.3) << " dBFS");
}

TEST_CASE("E13 engine: Resonance が低ければ、低い Cutoff で Slope を切り替えても「ボッ」といわない") {
    // 新しい側は 0 から始まる。混ぜるのが速すぎると、落ち着く前の低音が膨らんで出る
    for (double resonance : {0.0, 50.0}) {
        double worst = 0.0;
        for (int from : {0, 1, 2}) {
            for (int to : {0, 1, 2}) {
                if (from == to) continue;
                for (int phase = 0; phase < 8; ++phase) {
                    Engine engine, before, after;
                    start(engine, kRate, 60, resonance, from);
                    start(before, kRate, 60, resonance, from);
                    start(after, kRate, 60, resonance, to);
                    const Signal in = sine(0.25, 60.0, kRate, 72000);
                    const std::size_t at = 48000 + static_cast<std::size_t>(phase) * 100;
                    Signal out(in.size());
                    engine.process(in.data(), nullptr, out.data(), nullptr, static_cast<int>(at));
                    engine.setParam(ParamId::Slope, to);
                    engine.process(&in[at], nullptr, &out[at], nullptr, static_cast<int>(in.size() - at));
                    const double steady = std::max(peak(run(before, in), 40000), peak(run(after, in), 40000));
                    worst = std::max(worst, peak(Samples(out.begin(), out.end()), at) / steady);
                }
            }
        }
        CAPTURE(resonance);
        CHECK(toDb(worst) < 1.0);
        MESSAGE("E13 Cutoff 60 Hz、Resonance " << resonance << " %: 切り替え中の山 ÷ 前後の大きいほう " << toDb(worst) << " dB");
    }
}

TEST_CASE("E14 engine: 混ぜている最中に Slope を変えても、最後の値に着く") {
    double worst = -999.0;
    for (int from : {0, 1, 2}) {
        for (int step : {1, 2}) {
            const Knobs between{1000, 90, (from + step) % 3};
            for (int to : {0, 1, 2}) {
                if (to != between.slope) worst = std::max(worst, jumpDb({1000, 90, from}, {1000, 90, to}, &between));
            }
        }
    }
    CHECK(worst < -58.0);
    MESSAGE("E14 " << worst << " dB");

    const Signal in = noise(0.3, 48000);
    for (int to : {0, 1, 2}) {
        CAPTURE(to);
        Engine engine, steady;
        start(engine, kRate, 1000, 50, (to + 1) % 3);
        start(steady, kRate, 1000, 50, to);
        Signal a = in, b = in;
        engine.process(a.data(), nullptr, a.data(), nullptr, 4800);
        engine.setParam(ParamId::Slope, (to + 2) % 3);
        engine.process(&a[4800], nullptr, &a[4800], nullptr, 144);
        engine.setParam(ParamId::Slope, (to + 1) % 3);
        engine.process(&a[4944], nullptr, &a[4944], nullptr, 144);
        engine.setParam(ParamId::Slope, to);
        engine.process(&a[5088], nullptr, &a[5088], nullptr, 48000 - 5088);
        steady.process(b.data(), nullptr, b.data(), nullptr, 48000);
        double difference = 0.0;
        for (std::size_t i = 38400; i < in.size(); ++i) {
            difference = std::max(difference, std::fabs(static_cast<double>(a[i]) - b[i]));
        }
        CHECK(difference < 1e-6);
    }
}

TEST_CASE("E14 engine: 休んでいる間のつまみは、最初の音から効く") {
    const Signal in = noise(0.3, 4800);
    Signal rest(4 * 48000 + 1000);
    for (std::size_t zeros : {std::size_t{0}, std::size_t{100}}) {
        CAPTURE(zeros);
        Engine engine, fresh;
        start(engine, kRate, 1000, 50, 0);
        run(engine, in);
        CHECK(peak(run(engine, rest), 4 * 48000) == 0.0);
        REQUIRE(engine.isSilent());
        setKnobs(engine, 3000, 70, 2);
        CHECK(peak(run(engine, Signal(zeros))) == 0.0);
        start(fresh, kRate, 3000, 70, 2);
        CHECK(run(engine, in) == run(fresh, in));
        CHECK_FALSE(engine.isSilent());
    }
}

TEST_CASE("E15 engine: どう区切って呼んでも同じ出力") {
    struct Event {
        std::size_t at;
        ParamId id;
        double plain;
    };
    // 音、4 秒を超える無音、また音
    const std::size_t total = 7 * 48000;
    Signal left = noise(0.5, total, 1), right = noise(0.5, total, 2);
    for (std::size_t i = 48000; i < 6 * 48000; ++i) left[i] = right[i] = 0.0f;
    std::vector<Event> events;
    Random random(9);
    for (std::size_t at = 0; at < total; at += static_cast<std::size_t>(1 + random.below(2000))) {
        events.push_back({at, ParamId::Cutoff, 20.0 * std::pow(2000.0, random.unit())});
        events.push_back({at, ParamId::Resonance, 100.0 * random.unit()});
        if (random.below(4) == 0) events.push_back({at, ParamId::Slope, static_cast<double>(random.below(3))});
    }
    const auto render = [&](std::size_t block) {
        Engine engine;
        engine.prepare(kRate);
        Signal out(2 * total);
        std::size_t next = 0;
        for (std::size_t at = 0; at < total;) {
            for (; next < events.size() && events[next].at == at; ++next) {
                engine.setParam(events[next].id, events[next].plain);
            }
            std::size_t end = std::min(total, (at / block + 1) * block);
            if (next < events.size()) end = std::min(end, events[next].at);
            engine.process(&left[at], &right[at], &out[at], &out[total + at], static_cast<int>(end - at));
            at = end;
        }
        return out;
    };
    const Signal want = render(4096);
    CHECK(peak(Samples(want.begin(), want.end())) > 0.1);
    for (std::size_t block : {1, 17, 64, 512}) {
        CAPTURE(block);
        CHECK(render(block) == want);
    }
}

TEST_CASE("E16 engine: reset の直後はすぐ効き、動き出した後は滑らかに着く(Cutoff は 20 ms、Resonance は 80 ms 以内)") {
    const std::size_t n = 4800, at = 24000;
    const auto levelAfter = [&](const Knobs& from, const Knobs& to, double hz, double seconds) {
        Engine engine;
        start(engine, kRate, from.cutoff, from.resonance, from.slope);
        const Signal in = sine(0.1, hz, kRate, at + n);
        Signal out(in.size());
        engine.process(in.data(), nullptr, out.data(), nullptr, static_cast<int>(at));
        setKnobs(engine, to.cutoff, to.resonance, to.slope);
        engine.process(&in[at], nullptr, &out[at], nullptr, static_cast<int>(n));
        const std::size_t begin = at + samplesFor(seconds, kRate);
        return toDb(amplitudeAt(Samples(&out[begin], &out[begin] + 960), hz, kRate));
    };
    // つまみが 1 % 残っていれば、8 kHz の音量は 0.6 dB、山の高さは 0.1 dB 違う
    CHECK(std::fabs(levelAfter({40000, 0, 0}, {1000, 0, 0}, 8000, 0.02) - levelAfter({1000, 0, 0}, {1000, 0, 0}, 8000, 0.02)) < 0.6);
    CHECK(std::fabs(levelAfter({1000, 0, 0}, {1000, 50, 0}, 1000, 0.08) - levelAfter({1000, 50, 0}, {1000, 50, 0}, 1000, 0.08)) < 0.1);

    // reset の後の setParam は、初めからその設定だったのと同じ。設定値は reset と prepare で残る
    const Signal in = noise(0.3, n);
    Engine engine, other;
    start(other, kRate, 1000, 50, 2);
    const Samples want = run(other, in);
    run(engine, in);
    engine.reset();
    setKnobs(engine, 1000, 50, 2);
    CHECK(run(engine, in) == want);
    engine.reset();
    CHECK(run(engine, in) == want);
    engine.prepare(kRate);
    CHECK(run(engine, in) == want);

    // 動き出した後は、すぐには効かない
    start(engine, kRate, 40000, 0, 2);
    run(engine, Signal(1, 0.1f));
    setKnobs(engine, 1000, 50, 2);
    CHECK(std::fabs(run(engine, Signal(20, 0.5f))[19] - 0.5) < 0.2);
}

TEST_CASE("E17 engine: 左右は混ざらず、モノラルは左と同じ") {
    const Signal in = noise(0.5, 24000);
    const int n = static_cast<int>(in.size());
    for (int slope : {0, 1, 2}) {
        CAPTURE(slope);
        Engine engine;
        Signal left(in.size(), 9.0f), right(in.size(), 9.0f), mono(in.size(), 9.0f);
        start(engine, kRate, 1000, 100, slope);
        engine.process(in.data(), nullptr, left.data(), right.data(), n);
        CHECK(right == Signal(in.size()));
        start(engine, kRate, 1000, 100, slope);
        engine.process(in.data(), nullptr, mono.data(), nullptr, n);
        CHECK(mono == left);

        // 右だけ。左が無くても同じ音になる
        start(engine, kRate, 1000, 100, slope);
        engine.process(nullptr, in.data(), left.data(), right.data(), n);
        CHECK(right == mono);
        CHECK(left == Signal(in.size()));

        // 入力と出力が同じ場所
        Signal a = in, b(in.size());
        start(engine, kRate, 1000, 100, slope);
        engine.process(a.data(), a.data(), a.data(), b.data(), n);
        CHECK(a == mono);
        CHECK(b == mono);
    }
}

TEST_CASE("E18 engine: setParam と process は確保しない") {
    Engine engine;
    engine.prepare(kRate);
    const Signal in = noise(0.5, 512);
    Signal left(512), right(512);
    Random random(4);
    const long before = allocationCount();
    for (int i = 0; i < 200; ++i) {
        setKnobs(engine, 20.0 * std::pow(2000.0, random.unit()), 100.0 * random.unit(), random.below(3));
        engine.process(in.data(), in.data(), left.data(), right.data(), 512);
    }
    engine.reset();
    CHECK(allocationCount() == before);
}

TEST_CASE("E19 engine: 軽い") {
    constexpr int kBlock = 64;
    const Signal in = noise(0.5, kBlock);
    Signal left(kBlock), right(kBlock);
    for (int slope : {0, 1, 2}) {
        Engine engine;
        start(engine, kRate, 1000, 100, slope);
        const Stopwatch watch;
        for (int i = 0; i < 10 * 48000 / kBlock; ++i) {
            engine.setParam(ParamId::Cutoff, i % 2 ? 500.0 : 2000.0);
            engine.process(in.data(), in.data(), left.data(), right.data(), kBlock);
        }
        const double load = watch.seconds() / 10.0;
        MESSAGE("E19 Slope " << slope << ": 実時間の " << 100.0 * load << " %");
        if (isTimingJudged()) CHECK(load < 0.05);
    }
}

TEST_CASE("E20 engine: 休符明けに Resonance が抜けない") {
    double worst = 0.0;
    for (int slope : {0, 1, 2}) {
        for (double resonance : {70.0, 90.0}) {
            const auto headAfter = [&](double rest) {
                Engine engine;
                start(engine, kRate, 1000, resonance, slope);
                const Signal burst = sine(0.1, 1000, kRate, samplesFor(0.3, kRate));
                run(engine, burst);
                run(engine, Signal(samplesFor(rest, kRate)));
                double power = 0.0;
                const Samples out = run(engine, burst);
                for (std::size_t i = 0; i < 960; ++i) power += out[i] * out[i];
                return 0.5 * toDb(power / 960.0);
            };
            CAPTURE(slope);
            CAPTURE(resonance);
            const double difference = std::fabs(headAfter(1.5) - headAfter(0.9));
            CHECK(difference < 0.5);
            worst = std::max(worst, difference);
        }
    }
    MESSAGE("E20 頭の差の最悪 " << worst << " dB");
}
