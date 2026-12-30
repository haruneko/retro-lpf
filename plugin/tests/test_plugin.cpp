#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "doctest.h"
#include "host.h"
#include "pluginterfaces/vst/ivstprocesscontext.h"
#include "public.sdk/source/common/memorystream.h"
#include "public.sdk/source/vst/hosting/module.h"
#include "public.sdk/source/vst/utility/stringconvert.h"

using namespace Steinberg;
using namespace Steinberg::Vst;
using rlpf::ParamId;

namespace {

// どのつまみも初期値でなく、音に効く設定。
const std::pair<ParamId, double> kUneven[] = {
    {ParamId::Cutoff, 700.0}, {ParamId::Resonance, 60.0}, {ParamId::Slope, 1.0}};

using Points = std::vector<std::pair<int32, ParamValue>>;

// SDK の ParameterChanges は点を並べ替え、同じ ID をまとめる。そうしないホストの代わり。
struct RawQueue : IParamValueQueue {
    ParamID id;
    Points points;
    RawQueue(ParamID i, Points p) : id(i), points(std::move(p)) {}
    virtual ~RawQueue() = default;
    ParamID PLUGIN_API getParameterId() override { return id; }
    int32 PLUGIN_API getPointCount() override { return static_cast<int32>(points.size()); }
    tresult PLUGIN_API getPoint(int32 i, int32& offset, ParamValue& value) override {
        if (i < 0 || i >= getPointCount()) return kResultFalse;
        offset = points[static_cast<std::size_t>(i)].first;
        value = points[static_cast<std::size_t>(i)].second;
        return kResultTrue;
    }
    tresult PLUGIN_API addPoint(int32, ParamValue, int32&) override { return kResultFalse; }
    tresult PLUGIN_API queryInterface(const TUID, void**) override { return kNoInterface; }
    uint32 PLUGIN_API addRef() override { return 1; }
    uint32 PLUGIN_API release() override { return 1; }
};

struct RawChanges : IParameterChanges {
    std::vector<RawQueue> queues;
    virtual ~RawChanges() = default;
    // 最後に、中身の無い列を 1 本足して答える
    int32 PLUGIN_API getParameterCount() override { return static_cast<int32>(queues.size()) + 1; }
    IParamValueQueue* PLUGIN_API getParameterData(int32 i) override {
        return i < static_cast<int32>(queues.size()) ? &queues[static_cast<std::size_t>(i)] : nullptr;
    }
    IParamValueQueue* PLUGIN_API addParameterData(const ParamID&, int32&) override { return nullptr; }
    tresult PLUGIN_API queryInterface(const TUID, void**) override { return kNoInterface; }
    uint32 PLUGIN_API addRef() override { return 1; }
    uint32 PLUGIN_API release() override { return 1; }
};

ParamValue norm(ParamId id, double plain) { return rlpf::plainToNormalized(id, plain); }

bool isAllZero(const Signal& s) {
    return std::all_of(s.begin(), s.end(), [](float x) { return x == 0.0f; });
}

double largestDifference(const Sound& a, const Sound& b) {
    REQUIRE(a.left.size() == b.left.size());
    REQUIRE(a.right.size() == b.right.size());
    double worst = 0.0;
    for (std::size_t i = 0; i < a.left.size(); ++i)
        worst = std::max(worst, std::fabs(double(a.left[i]) - b.left[i]));
    for (std::size_t i = 0; i < a.right.size(); ++i)
        worst = std::max(worst, std::fabs(double(a.right[i]) - b.right[i]));
    return worst;
}

void setUneven(Host& h, Reference& ref) {
    for (const auto& [id, plain] : kUneven) {
        h.param(0, id, plain);
        ref.param(id, plain);
    }
}

}  // namespace

// ---- P1、P7: 登録

TEST_CASE("できあがったバンドル: ID、名前、分類、版") {
    std::string error;
    const auto module = VST3::Hosting::Module::create(RLPF_BUNDLE, error);
    CAPTURE(error);
    const bool isLoaded = module != nullptr;  // doctest は shared_ptr を文字にできない
    REQUIRE(isLoaded);
    const auto& factory = module->getFactory();
    CHECK(factory.info().vendor() == "Hal@shurabaP");
    CHECK(factory.info().url() == "https://github.com/haruneko/retro-lpf");
    CHECK(factory.info().email().empty());
    const auto classes = factory.classInfos();
    REQUIRE(classes.size() == 1);
    // 公開後は変えない値なので、ids.h を使わずにここにも書く
    const FUID expected(0xF4C5B87F, 0xE8A04508, 0x99304E2B, 0xAF5404C6);
    CHECK(FUID::fromTUID(classes[0].ID().data()) == expected);
    CHECK(classes[0].name() == "Retro-LPF");
    CHECK(classes[0].category() == kVstAudioEffectClass);
    CHECK(classes[0].subCategoriesString() == "Fx|Filter");
    CHECK(classes[0].version() == RLPF_VERSION);  // 版は公開のたびに上がるので、CMake の版と比べる
}

TEST_CASE("登録: パラメータは中核の表のとおり") {
    Host h;
    REQUIRE(h.plugin->getParameterCount() == rlpf::kParamCount);
    int32 i = 0;
    for (const rlpf::ParamInfo& p : rlpf::paramTable()) {
        CAPTURE(p.name);
        ParameterInfo info{};
        REQUIRE(h.plugin->getParameterInfo(i++, info) == kResultTrue);
        CHECK(info.id == tag(p.id));
        CHECK(StringConvert::convert(info.title) == p.name);
        CHECK(StringConvert::convert(info.units).empty());
        CHECK(info.stepCount == p.stepCount);
        CHECK(info.defaultNormalizedValue == norm(p.id, p.defaultPlain));
        CHECK(info.flags == int32(ParameterInfo::kCanAutomate |
                                  (p.id == ParamId::Slope ? ParameterInfo::kIsList : 0)));
        CHECK(h.plugin->getParamNormalized(info.id) == info.defaultNormalizedValue);
        for (double n : {0.0, 0.3, 0.5, 0.7, 1.0}) {
            const double plain = rlpf::normalizedToPlain(p.id, n);
            CHECK(h.plugin->normalizedParamToPlain(info.id, n) == plain);
            CHECK(h.plugin->plainParamToNormalized(info.id, plain) == norm(p.id, plain));
        }
    }
}

TEST_CASE("登録: 値の表示") {
    Host h;
    const struct { ParamId id; double plain; const char* text; } cases[] = {
        {ParamId::Cutoff, 20, "20.0 Hz"},      {ParamId::Cutoff, 632, "632 Hz"},
        {ParamId::Cutoff, 1250, "1.25 kHz"},   {ParamId::Cutoff, 40000, "40.0 kHz"},
        {ParamId::Resonance, 50, "50.0 %"},    {ParamId::Slope, 0, "-12 dB"},
        {ParamId::Slope, 1, "-18 dB"},         {ParamId::Slope, 2, "-24 dB"}};
    for (const auto& c : cases) {
        String128 text{};
        REQUIRE(h.plugin->getParamStringByValue(tag(c.id), norm(c.id, c.plain), text) == kResultTrue);
        CHECK(StringConvert::convert(text) == c.text);
    }
}

TEST_CASE("登録: DAW 側の文字入力は、画面の数値入力と同じ読み方。壊れた文字でも例外を漏らさない") {
    Host h;
    const struct { ParamId id; std::u16string text; double plain; } readable[] = {
        {ParamId::Cutoff, u"1.25 kHz", 1250},
        {ParamId::Cutoff, u"\uFF11\uFF4B\uFF28\uFF5A", 1000},  // １ｋＨｚ
        {ParamId::Cutoff, u"99999", 40000},
        {ParamId::Resonance, u"\uFF15\uFF10\uFF05", 50},  // ５０％
        {ParamId::Resonance, u"-1", 0},
        {ParamId::Slope, u"-18 dB", 1},
        {ParamId::Slope, u"24", 2},
    };
    for (const auto& c : readable) {
        CAPTURE(StringConvert::convert(c.text));
        std::u16string typed = c.text;
        ParamValue v = -1.0;
        CHECK(h.plugin->getParamValueByString(tag(c.id), typed.data(), v) == kResultTrue);
        CHECK(v == norm(c.id, c.plain));
    }
    const std::pair<ParamId, std::u16string> unreadable[] = {
        {ParamId::Cutoff, u""}, {ParamId::Cutoff, u"1e3"}, {ParamId::Resonance, u"50 hz"}, {ParamId::Slope, u"-6 dB"},
        // 対になっていないサロゲート(UTF-8 にできない文字)
        {ParamId::Cutoff, std::u16string{char16_t(0xDC00), u'1'}},
        {ParamId::Cutoff, std::u16string{u'1', char16_t(0xD800)}},
        {ParamId::Slope, std::u16string{char16_t(0xD800), u'1'}},
    };
    for (const auto& [id, text] : unreadable) {
        CAPTURE(tag(id));
        CAPTURE(text.size());
        std::u16string typed = text;
        ParamValue v = 0.25;
        bool hasThrown = false;
        tresult result = kResultTrue;
        try {
            result = h.plugin->getParamValueByString(tag(id), typed.data(), v);
        } catch (...) {
            hasThrown = true;
        }
        CHECK_FALSE(hasThrown);
        CHECK(result != kResultTrue);
        CHECK(v == 0.25);
    }
}

// ---- P3: 配線

TEST_CASE("バス: 音声の入力 1 本と出力 1 本。初めはどちらもステレオ。32 bit float だけ") {
    const IPtr<rlpf::Plugin> plugin = owned(new rlpf::Plugin);
    REQUIRE(plugin->initialize(nullptr) == kResultOk);
    CHECK(plugin->getBusCount(kAudio, kInput) == 1);
    CHECK(plugin->getBusCount(kAudio, kOutput) == 1);
    CHECK(plugin->getBusCount(kEvent, kInput) == 0);
    CHECK(plugin->getBusCount(kEvent, kOutput) == 0);
    SpeakerArrangement in = 0, out = 0;
    CHECK(plugin->getBusArrangement(kInput, 0, in) == kResultTrue);
    CHECK(plugin->getBusArrangement(kOutput, 0, out) == kResultTrue);
    CHECK(in == SpeakerArr::kStereo);
    CHECK(out == SpeakerArr::kStereo);
    CHECK(plugin->canProcessSampleSize(kSample32) == kResultTrue);
    CHECK(plugin->canProcessSampleSize(kSample64) != kResultTrue);
    plugin->terminate();
}

TEST_CASE("バスの配線: モノラルどうしとステレオどうしだけを受ける。断る時はステレオどうしに直す") {
    using Arrangements = std::vector<SpeakerArrangement>;
    constexpr auto kMono = SpeakerArr::kMono;
    constexpr auto kStereo = SpeakerArr::kStereo;
    constexpr auto k51 = SpeakerArr::k51;
    struct Case {
        const char* name;
        Arrangements in, out;
        bool isAccepted;
    };
    const Case cases[] = {
        {"ステレオ → ステレオ", {kStereo}, {kStereo}, true},
        {"モノラル → モノラル", {kMono}, {kMono}, true},
        {"モノラル → ステレオ", {kMono}, {kStereo}, false},
        {"ステレオ → モノラル", {kStereo}, {kMono}, false},
        {"5.1 → 5.1", {k51}, {k51}, false},
        {"入力が 2 本", {kMono, kMono}, {kMono}, false},
        {"出力が 2 本", {kStereo}, {kStereo, kStereo}, false},
        {"入力が無い", {}, {kStereo}, false},
        {"出力が無い", {kStereo}, {}, false},
    };
    for (const Case& c : cases) {
        CAPTURE(c.name);
        // どの配線の後でも同じ答えになる
        for (int first : {1, 2}) {
            Host h(first);
            h.plugin->setActive(false);
            Arrangements in = c.in, out = c.out;
            CHECK(h.plugin->setBusArrangements(in.data(), static_cast<int32>(in.size()), out.data(),
                                               static_cast<int32>(out.size())) ==
                  (c.isAccepted ? kResultTrue : kResultFalse));
            const SpeakerArrangement expected = c.isAccepted ? c.in[0] : kStereo;
            SpeakerArrangement inAfter = 0, outAfter = 0;
            h.plugin->getBusArrangement(kInput, 0, inAfter);
            h.plugin->getBusArrangement(kOutput, 0, outAfter);
            CHECK(inAfter == expected);
            CHECK(outAfter == expected);
        }
    }
}

TEST_CASE("音が出る: モノラルでもステレオでも、中核を直接呼んだ結果とビット単位で一致する") {
    const Signal l = noise(1, 48000), r = noise(2, 48000);
    for (int channels : {1, 2}) {
        CAPTURE(channels);
        Host h(channels);
        Reference ref(channels);
        for (bool isUneven : {false, true}) {  // 初期値のまま、つまみを変えた後
            CAPTURE(isUneven);
            if (isUneven) setUneven(h, ref);
            const Sound out = h.run(l, r);
            CHECK(signals::peak({out.left.begin(), out.left.end()}) > 0.05);
            CHECK((out == ref.run(l, r)));
            CHECK(h.outBus.silenceFlags == 0);
        }
    }
}

TEST_CASE("設定が音に効く: つまみを 1 つずつ変えても、中核と同じ結果") {
    const Signal l = noise(3), r = noise(4);
    for (const auto& [id, plain] : kUneven) {
        CAPTURE(tag(id));
        Host h;
        Reference ref, untouched;
        // Resonance と Slope は、全開のままでは音にほとんど出ない
        h.param(0, ParamId::Cutoff, id == ParamId::Cutoff ? plain : 2000.0);
        ref.param(ParamId::Cutoff, 2000.0);
        untouched.param(ParamId::Cutoff, 2000.0);
        if (id != ParamId::Cutoff) h.param(0, id, plain);
        ref.param(id, plain);
        const Sound out = h.run(l, r);
        CHECK((out == ref.run(l, r)));
        CHECK_FALSE((out == untouched.run(l, r)));
    }
}

TEST_CASE("入力が無い・足りない時は無音として処理し、出力を全部書く") {
    Host h;
    const Signal l = h.left, r = h.right, quiet = silence(l.size());
    bool hasLeft = false, hasRight = false;
    SUBCASE("バスが無い") {
        h.data.numInputs = 0;
        h.data.inputs = nullptr;
    }
    SUBCASE("0 チャンネル") { h.inBus.numChannels = 0; }
    SUBCASE("チャンネルの並びが空") { h.inBus.channelBuffers32 = nullptr; }
    SUBCASE("右のポインターが空") {
        h.in[1] = nullptr;
        hasLeft = true;
    }
    SUBCASE("1 チャンネルだけ") {
        h.inBus.numChannels = 1;
        hasLeft = true;
    }
    SUBCASE("左に無音の印") {
        h.inBus.silenceFlags = 1;
        hasRight = true;
    }
    SUBCASE("右に無音の印") {
        h.inBus.silenceFlags = 2;
        hasLeft = true;
    }
    h.process();
    CHECK((Sound{h.outL, h.outR} == Reference().run(hasLeft ? l : quiet, hasRight ? r : quiet)));
}

TEST_CASE("出力のバッファが無い呼び出しでは何も書かない") {
    Host h;
    const Signal untouched(h.left.size(), 99.0f);
    SUBCASE("0 サンプル") { h.data.numSamples = 0; }
    SUBCASE("バスが無い") {
        h.data.numOutputs = 0;
        h.data.outputs = nullptr;
    }
    SUBCASE("0 チャンネル") { h.outBus.numChannels = 0; }
    SUBCASE("チャンネルの並びが空") { h.outBus.channelBuffers32 = nullptr; }
    SUBCASE("左のポインターが空") { h.out[0] = nullptr; }
    SUBCASE("右のポインターが空") { h.out[1] = nullptr; }
    h.process();
    CHECK((h.outL == untouched));
    CHECK((h.outR == untouched));
}

TEST_CASE("入力と出力が同じ場所でも、別の場所の時と同じ結果になる") {
    const Signal l = noise(5), r = noise(6);
    for (int channels : {1, 2}) {
        CAPTURE(channels);
        Host h(channels);
        Reference ref(channels);
        setUneven(h, ref);
        h.jump(1000, ParamId::Cutoff, 3000.0);  // 途中で区切っても、読む前の入力を壊さない
        h.load(l, r);
        h.outBus.channelBuffers32 = h.in;
        Sound expected = ref.run(slice(l, 0, 1000), slice(r, 0, 1000));
        ref.param(ParamId::Cutoff, 3000.0);
        expected += ref.run(slice(l, 1000, l.size() - 1000), slice(r, 1000, r.size() - 1000));
        h.process();
        CHECK((Sound{h.left, h.right} == expected));
    }
}

// ---- P4: オートメーション

namespace {

// from の次のサンプルから to までを、1 サンプルずつ直線で動かした時の音。
Sound runLine(Reference& ref, const Signal& l, const Signal& r, ParamId id, int32 from, double y1,
              int32 to, double y2) {
    Sound out;
    for (int32 i = from + 1; i <= to; ++i) {
        ref.normalized(id, i == to ? y2 : y1 + (y2 - y1) * (i - from) / (to - from));
        const auto at = static_cast<std::size_t>(i);
        out += ref.run(slice(l, at, 1), slice(r, at, 1));
    }
    return out;
}

}  // namespace

TEST_CASE("オートメーション: 前の点から次の点までは直線") {
    const Signal l = noise(41), r = noise(42);
    for (const auto& [id, plain] : kUneven) {
        CAPTURE(tag(id));
        const double start = norm(id, rlpf::findParam(id)->defaultPlain), middle = norm(id, plain);
        Host h;
        Reference ref;
        if (id != ParamId::Cutoff) {  // 全開のままでは、ほかのつまみが音にほとんど出ない
            h.param(0, ParamId::Cutoff, 2000.0);
            h.flush();
            ref.param(ParamId::Cutoff, 2000.0);
        }
        h.point(999, id, middle);
        h.point(4095, id, 0.4);
        Sound expected = runLine(ref, l, r, id, -1, start, 999, middle);
        expected += runLine(ref, l, r, id, 999, middle, 4095, 0.4);
        CHECK((h.run(l, r) == expected));
        h.point(4095, id, 0.25);  // 前のブロックの最後の点から続く
        CHECK((h.run(l, r) == runLine(ref, l, r, id, -1, 0.4, 4095, 0.25)));
        CHECK((h.run(l, r) == ref.run(l, r)));
    }
}

TEST_CASE("オートメーション: 段(2 点)は、その位置で効く") {
    const Signal l = noise(11), r = noise(12);
    Host h;
    Reference ref;
    h.jump(37, ParamId::Cutoff, 500.0);
    h.jump(100, ParamId::Resonance, 70.0);
    h.jump(100, ParamId::Slope, 2.0);
    h.jump(2000, ParamId::Cutoff, 5000.0);
    Sound expected = ref.run(slice(l, 0, 37), slice(r, 0, 37));
    ref.param(ParamId::Cutoff, 500.0);
    expected += ref.run(slice(l, 37, 63), slice(r, 37, 63));
    ref.param(ParamId::Resonance, 70.0);
    ref.param(ParamId::Slope, 2.0);
    expected += ref.run(slice(l, 100, 1900), slice(r, 100, 1900));
    ref.param(ParamId::Cutoff, 5000.0);
    expected += ref.run(slice(l, 2000, 2096), slice(r, 2000, 2096));
    CHECK((h.run(l, r) == expected));
    CHECK((h.run(l, r) == ref.run(l, r)));  // 変えた値は次のブロックにも残る
}

TEST_CASE("オートメーション: ブロックの外の位置。前は頭で、後ろは最後に適用する") {
    const Signal l = noise(13), r = noise(14);
    Host h;
    Reference ref;
    h.param(-5, ParamId::Cutoff, 800.0);
    h.param(4096, ParamId::Resonance, 50.0);
    h.param(99999, ParamId::Slope, 2.0);
    ref.param(ParamId::Cutoff, 800.0);
    CHECK((h.run(l, r) == ref.run(l, r)));
    ref.param(ParamId::Resonance, 50.0);
    ref.param(ParamId::Slope, 2.0);
    CHECK((h.run(l, r) == ref.run(l, r)));
}

TEST_CASE("オートメーション: 点が逆順、ID の重なり、未知の ID、空の列、非数でも落ちない") {
    const Signal l = noise(15), r = noise(16);
    Host h;
    Reference ref;
    RawChanges raw;
    // 未知の ID の列が多くても、後ろの列を読み落とさない
    for (ParamID id : {0u, 99u, 103u, 203u, 300u, 999u, 0xffffffffu})
        raw.queues.emplace_back(id, Points{{0, 1.0}});
    raw.queues.emplace_back(tag(ParamId::Slope), Points{});
    raw.queues.emplace_back(tag(ParamId::Cutoff), Points{{200, 0.3}, {100, 0.4}});
    raw.queues.emplace_back(tag(ParamId::Cutoff), Points{{50, 0.6}, {300, 0.8}});
    raw.queues.emplace_back(tag(ParamId::Resonance),
                            Points{{400, std::numeric_limits<double>::quiet_NaN()}});
    h.data.inputParameterChanges = &raw;
    Sound expected = runLine(ref, l, r, ParamId::Cutoff, -1, 1.0, 50, 0.6);
    expected += runLine(ref, l, r, ParamId::Cutoff, 50, 0.6, 199, 0.6 + (0.3 - 0.6) * 149 / 150);
    ref.normalized(ParamId::Cutoff, 0.3);
    ref.normalized(ParamId::Cutoff, 0.4);  // 過去の位置の点は、その場で適用
    expected += ref.run(slice(l, 200, 1), slice(r, 200, 1));
    expected += runLine(ref, l, r, ParamId::Cutoff, 200, 0.4, 300, 0.8);
    expected += ref.run(slice(l, 301, 3795), slice(r, 301, 3795));
    CHECK(largestDifference(h.run(l, r), expected) <= 1e-6);  // 直線の値は計算の順で 1 ビット変わる
}

TEST_CASE("音を処理しない呼び出しでも、パラメータの変更は効く") {
    const Signal l = noise(17), r = noise(18);
    Host h;
    Reference ref;
    h.param(0, ParamId::Cutoff, 300.0);
    h.param(10, ParamId::Cutoff, 900.0);  // 同じパラメータでは最後の点が残る
    ref.param(ParamId::Cutoff, 900.0);
    SUBCASE("パラメータだけの呼び出し") { h.flush(); }
    SUBCASE("0 サンプル") { h.run({}, {}); }
    SUBCASE("出力が無い") {
        h.data.numOutputs = 0;
        h.run(l, r);
        h.data.numOutputs = 1;
    }
    CHECK((h.run(l, r) == ref.run(l, r)));
}

TEST_CASE("変更の列が無くても処理する") {
    const Signal l = noise(19), r = noise(20);
    Host h;
    h.data.inputParameterChanges = nullptr;
    CHECK((h.run(l, r) == Reference().run(l, r)));
}

TEST_CASE("区切る大きさと処理モードで結果が変わらない: 段") {
    const std::size_t total = 24000;
    const Signal l = noise(21, total), r = noise(22, total);
    Sound first;
    for (const int32 mode : {int32(kRealtime), int32(kOffline)}) {
        for (const std::size_t block : {std::size_t{1}, std::size_t{7}, std::size_t{64},
                                        std::size_t{512}, std::size_t{4096}}) {
            CAPTURE(mode);
            CAPTURE(block);
            Host h(2, 48000.0, mode);
            Sound all;
            for (std::size_t from = 0; from < total; from += block) {
                const std::size_t n = std::min(block, total - from);
                // 1000 サンプルごとに 3 つとも動かす
                for (std::size_t at = 0; at < total; at += 1000) {
                    if (at < from || at >= from + n) continue;
                    const double x = static_cast<double>(at / 1000 * 7 % 11) / 10.0;
                    for (const rlpf::ParamInfo& p : rlpf::paramTable())
                        h.jump(static_cast<int32>(at - from), p.id, rlpf::normalizedToPlain(p.id, x));
                }
                all += h.run(slice(l, from, n), slice(r, from, n));
            }
            if (first.left.empty()) first = all;
            CHECK_FALSE(isAllZero(all.left));
            CHECK((all == first));
        }
    }
}

TEST_CASE("区切る大きさと処理モードで結果が変わらない: 直線") {
    const std::size_t total = 8192;
    const Signal l = noise(45, total), r = noise(46, total);
    const auto cutoff = [](std::size_t at) { return 0.2 + 0.6 * static_cast<double>(at) / 8191.0; };
    const auto resonance = [](std::size_t at) { return 0.9 - 0.8 * static_cast<double>(at) / 8191.0; };
    Sound first;
    for (const int32 mode : {int32(kRealtime), int32(kOffline)}) {
        for (const std::size_t block : {std::size_t{64}, std::size_t{512}, std::size_t{4096}}) {
            // ブロックの頭の点を省き、最後の 1 点だけを渡すホストもある
            for (bool hasHead : {true, false}) {
                CAPTURE(mode);
                CAPTURE(block);
                CAPTURE(hasHead);
                Host h(2, 48000.0, mode);
                Sound all;
                for (std::size_t from = 0; from < total; from += block) {
                    if (hasHead || from == 0) {
                        h.point(0, ParamId::Cutoff, cutoff(from));
                        h.point(0, ParamId::Resonance, resonance(from));
                    }
                    h.point(static_cast<int32>(block - 1), ParamId::Cutoff, cutoff(from + block - 1));
                    h.point(static_cast<int32>(block - 1), ParamId::Resonance, resonance(from + block - 1));
                    all += h.run(slice(l, from, block), slice(r, from, block));
                }
                if (first.left.empty()) first = all;
                CHECK(largestDifference(all, first) <= 1e-6);
            }
        }
    }
    // 直線は、動かさない時と違う音になっている
    CHECK(largestDifference(first, Reference().run(l, r)) > 0.01);
}

// ---- P5: 止める、始める、遅れと余韻

TEST_CASE("setProcessing: 再開した時に、止まる前の音を出さない。設定は残る") {
    const Signal l = noise(25), r = noise(26);
    Host h;
    REQUIRE(h.plugin->setProcessing(true) == kResultOk);
    Reference ref;
    setUneven(h, ref);
    h.run(l, r);
    h.param(0, ParamId::Cutoff, 200.0);
    h.run(l, r);
    REQUIRE(h.plugin->setProcessing(false) == kResultOk);
    REQUIRE(h.plugin->setProcessing(true) == kResultOk);
    ref.param(ParamId::Cutoff, 200.0);
    SUBCASE("すぐに音が来る") {}
    SUBCASE("先に、パラメータだけの呼び出しが来る") {
        h.param(0, ParamId::Resonance, 20.0);
        ref.param(ParamId::Resonance, 20.0);
        h.flush();
    }
    CHECK((h.run(l, r) == ref.run(l, r)));
    CHECK((h.run(l, r) == ref.run(l, r)));  // 2 回目のブロックでは消さない
}

TEST_CASE("setActive: サンプルレートを反映し、古い音を消して設定を残す") {
    const Signal l = noise(23), r = noise(24);
    Host h;
    Reference ref(2, 96000.0);
    setUneven(h, ref);
    h.run(l, r);
    h.param(0, ParamId::Cutoff, 200.0);  // 動いている途中で止める
    h.run(slice(l, 0, 10), slice(r, 0, 10));
    h.plugin->setActive(false);
    h.setup(96000.0);
    h.plugin->setActive(true);
    ref.param(ParamId::Cutoff, 200.0);
    CHECK((h.run(l, r) == ref.run(l, r)));
}

TEST_CASE("再生の開始と停止では、鳴っている音が途切れない") {
    const Signal l = noise(49), r = noise(50);
    Host h;
    Reference ref;
    setUneven(h, ref);
    ProcessContext context{};
    h.data.processContext = &context;
    for (const uint32 state : {0u, uint32{ProcessContext::kPlaying}, 0u, uint32{ProcessContext::kPlaying}}) {
        context.state = state;
        CHECK((h.run(l, r) == ref.run(l, r)));
    }
}

TEST_CASE("遅れは 3 サンプル、余韻はサンプルレートだけで決まる") {
    const IPtr<rlpf::Plugin> plugin = owned(new rlpf::Plugin);
    REQUIRE(plugin->initialize(nullptr) == kResultOk);
    for (double rate : {44100.0, 48000.0, 96000.0, 192000.0}) {
        CAPTURE(rate);
        ProcessSetup setup{kRealtime, kSample32, 512, rate};
        REQUIRE(plugin->setupProcessing(setup) == kResultOk);
        const auto expected = static_cast<uint32>(rate * 4.0);
        // setActive の前でも後でも同じ
        CHECK(plugin->getTailSamples() == expected);
        CHECK(plugin->getLatencySamples() == 3);
        REQUIRE(plugin->setActive(true) == kResultOk);
        CHECK(plugin->getTailSamples() == expected);
        CHECK(plugin->getLatencySamples() == 3);
        REQUIRE(plugin->setActive(false) == kResultOk);
    }
    plugin->terminate();
}

// ---- P6: 無音の印

TEST_CASE("無音の印: 無音のままなら立ち、音の後は、入力が 0 になって 4 秒で立つ") {
    for (int channels : {1, 2}) {
        CAPTURE(channels);
        const uint64 all = channels == 1 ? 1 : 3;
        const Signal quiet = silence(4800), sound = noise(27, 4800);
        Host h(channels);
        h.param(0, ParamId::Cutoff, 100.0);
        h.param(0, ParamId::Resonance, 100.0);
        h.run(quiet, quiet);
        CHECK(h.outBus.silenceFlags == all);
        CHECK(isAllZero(h.outL));
        h.run(sound, quiet);
        CHECK(h.outBus.silenceFlags == 0);
        for (int i = 1; i <= 41; ++i) {  // 0.1 秒ずつ
            h.run(quiet, quiet);
            CAPTURE(i);
            // 印が立つなら、ブロックの全部が 0
            if (h.outBus.silenceFlags != 0) CHECK((isAllZero(h.outL) && isAllZero(h.outR)));
            if (i < 40) CHECK(h.outBus.silenceFlags == 0);
        }
        CHECK(h.outBus.silenceFlags == all);
        CHECK(h.plugin->getTailSamples() == 192000);
    }
}

TEST_CASE("無音の印: ブロックの途中で鳴り終わった時は立てない") {
    Host h;
    Signal in = silence(48000 * 5);
    in[0] = 0.5f;
    h.run(in, in);
    CHECK_FALSE(isAllZero(h.outL));
    CHECK(h.outBus.silenceFlags == 0);
    h.run(silence(64), silence(64));
    CHECK(h.outBus.silenceFlags == 3);
}

TEST_CASE("無音の印が付いた入力は、中身があっても無音として扱い、途中で区切った後ろにも効く") {
    Host h;
    h.param(1000, ParamId::Cutoff, 300.0);
    h.inBus.silenceFlags = 3;
    const Signal quiet = silence(4096);
    CHECK((h.run(noise(7), noise(8)) == Sound{quiet, quiet}));
    CHECK(h.outBus.silenceFlags == 3);
}

// ---- P2: 状態

namespace {

// 状態のバイト列。ホストの CPU に関係なくリトルエンディアンで組む(DESIGN §4.4)。
struct Bytes {
    std::vector<char> data;
    Bytes& text(const char* s) {
        data.insert(data.end(), s, s + std::strlen(s));
        return *this;
    }
    Bytes& bits(std::uint64_t v, int size) {
        for (int i = 0; i < size; ++i) data.push_back(static_cast<char>((v >> (8 * i)) & 0xff));
        return *this;
    }
    Bytes& i32(int v) { return bits(static_cast<std::uint32_t>(v), 4); }
    Bytes& item(std::uint32_t id, double v) {
        std::uint64_t u = 0;
        std::memcpy(&u, &v, sizeof u);
        return bits(id, 4).bits(u, 8);
    }
    static Bytes header(int version, int count) { return Bytes().text("RLPF").i32(version).i32(count); }
};

tresult load(rlpf::Plugin& plugin, std::vector<char> bytes) {
    Steinberg::MemoryStream stream(bytes.data(), static_cast<TSize>(bytes.size()));
    return plugin.setState(&stream);
}
tresult load(rlpf::Plugin& plugin, const Bytes& b) { return load(plugin, b.data); }

std::vector<char> save(rlpf::Plugin& plugin) {
    Steinberg::MemoryStream stream;
    REQUIRE(plugin.getState(&stream) == kResultOk);
    return {stream.getData(), stream.getData() + stream.getSize()};
}

double plainOf(rlpf::Plugin& plugin, ParamId id) {
    return rlpf::normalizedToPlain(id, plugin.getParamNormalized(tag(id)));
}

Bytes stateOf(double cutoff, double resonance, double slope) {
    return Bytes::header(1, 3).item(100, cutoff).item(101, resonance).item(102, slope);
}

// 値をそのまま中核に渡した時の音。
Sound directly(double cutoff, double resonance, int slope, const Signal& l, const Signal& r) {
    Reference ref;
    signals::setKnobs(ref.engine, cutoff, resonance, slope);
    return ref.run(l, r);
}

}  // namespace

TEST_CASE("状態: 書き出しの形式") {
    Host h;
    CHECK((save(*h.plugin) == stateOf(40000, 0, 0).data));  // 初期値
    // 正規化値から戻しても端数が出ない値を選ぶ
    h.plugin->setParamNormalized(100, 0.0);
    h.plugin->setParamNormalized(101, 0.5);
    h.plugin->setParamNormalized(102, 1.0);
    CHECK((save(*h.plugin) == stateOf(20, 50, 2).data));
}

TEST_CASE("状態: 書き出して別のものに読み込むと、値と、最初のサンプルからの音が一致する") {
    const Signal l = noise(31), r = noise(32);
    Host a, b;
    for (const auto& [id, plain] : kUneven) a.plugin->setParamNormalized(tag(id), norm(id, plain));
    const std::vector<char> saved = save(*a.plugin);
    Sound out;
    SUBCASE("動いているものに読み込む") {
        REQUIRE(load(*b.plugin, saved) == kResultOk);
        out = b.run(l, r);
    }
    SUBCASE("setActive の前に読み込む") {
        b.plugin->setActive(false);
        REQUIRE(load(*b.plugin, saved) == kResultOk);
        b.plugin->setActive(true);
        b.plugin->setProcessing(true);
        out = b.run(l, r);
    }
    SUBCASE("setProcessing の後、パラメータだけの呼び出しが先に来る") {
        b.plugin->setProcessing(true);
        REQUIRE(load(*b.plugin, saved) == kResultOk);
        b.flush();
        out = b.run(l, r);
    }
    for (const auto& [id, plain] : kUneven) {
        CAPTURE(tag(id));
        CHECK(plainOf(*b.plugin, id) == doctest::Approx(plain).epsilon(1e-12));
    }
    CHECK(largestDifference(out, directly(700, 60, 1, l, r)) <= 1e-6);
}

TEST_CASE("状態: 鳴らしている途中で読み込むと、滑らかに変わる") {
    const Signal l = noise(35), r = noise(36);
    Host h;
    Reference ref;
    CHECK((h.run(l, r) == ref.run(l, r)));
    REQUIRE(load(*h.plugin, stateOf(700, 60, 1)) == kResultOk);
    signals::setKnobs(ref.engine, 700, 60, 1);
    CHECK((h.run(l, r) == ref.run(l, r)));
}

TEST_CASE("状態: オートメーションの直線は、読み込んだ値から続く") {
    const Signal l = noise(43), r = noise(44);
    Host h;
    Reference ref;
    const double start = norm(ParamId::Cutoff, 300);
    REQUIRE(load(*h.plugin, stateOf(300, 0, 0)) == kResultOk);
    h.point(4095, ParamId::Cutoff, 0.8);
    CHECK((h.run(l, r) == runLine(ref, l, r, ParamId::Cutoff, -1, start, 4095, 0.8)));
}

TEST_CASE("状態: 同じブロックのパラメータ変更は、読み込んだ値より後に効く") {
    const Signal l = noise(37), r = noise(38);
    Host h;
    REQUIRE(load(*h.plugin, Bytes::header(1, 1).item(100, 50.0)) == kResultOk);
    h.param(0, ParamId::Cutoff, 40000.0);
    CHECK((h.run(l, r) == Reference().run(l, r)));
}

TEST_CASE("状態: 知らない ID は飛ばし、無い ID は初期値、範囲外と非数は丸める") {
    const Signal l = noise(39), r = noise(40);
    Host h;
    rlpf::Plugin& p = *h.plugin;
    REQUIRE(load(p, stateOf(700, 60, 1)) == kResultOk);
    SUBCASE("知らない ID、範囲外") {
        REQUIRE(load(p, Bytes::header(1, 4).item(12345, 3.0).item(100, 1.0).item(101, 1e9).item(102, 1.6)) == kResultOk);
        CHECK(plainOf(p, ParamId::Cutoff) == 20.0);
        CHECK(plainOf(p, ParamId::Resonance) == 100.0);
        CHECK(plainOf(p, ParamId::Slope) == 2.0);
        CHECK((h.run(l, r) == directly(20, 100, 2, l, r)));
    }
    SUBCASE("欠け、非数、無限大") {
        const double nan = std::numeric_limits<double>::quiet_NaN();
        const double inf = std::numeric_limits<double>::infinity();
        REQUIRE(load(p, Bytes::header(1, 2).item(100, nan).item(101, -inf)) == kResultOk);
        CHECK(plainOf(p, ParamId::Cutoff) == 40000.0);
        CHECK(plainOf(p, ParamId::Resonance) == 0.0);
        CHECK(plainOf(p, ParamId::Slope) == 0.0);
        CHECK((h.run(l, r) == directly(40000, 0, 0, l, r)));
    }
}

TEST_CASE("状態: 版が新しくても、後ろに続きがあっても読む") {
    Host h;
    CHECK(load(*h.plugin, Bytes::header(2, 1).item(101, 25.0).text("extra")) == kResultOk);
    CHECK(plainOf(*h.plugin, ParamId::Resonance) == 25.0);
}

TEST_CASE("状態: 壊れていれば失敗を返し、何も変えない") {
    Host h;
    rlpf::Plugin& p = *h.plugin;
    p.setParamNormalized(tag(ParamId::Resonance), 0.4);
    const auto before = save(p);
    Bytes truncated = Bytes::header(1, 2).item(100, 1.0).item(102, 1.0);
    truncated.data.pop_back();
    const std::vector<char> broken[] = {
        {},
        Bytes().text("RLP").data,
        Bytes().text("SPNR").i32(1).i32(1).item(100, 1.0).data,
        Bytes().text("RLPF").i32(1).data,
        Bytes::header(0, 1).item(100, 1.0).data,
        Bytes::header(1, -1).item(100, 1.0).data,
        Bytes::header(1, 2000000000).item(100, 1.0).data,
        truncated.data,
    };
    for (const auto& bytes : broken) {
        CAPTURE(bytes.size());
        CHECK(load(p, bytes) != kResultOk);
        CHECK((save(p) == before));
    }
    CHECK(p.setState(nullptr) != kResultOk);
    CHECK(p.getState(nullptr) != kResultOk);
    // 音の側にも何も渡っていない
    const Signal l = noise(41), r = noise(42);
    CHECK((h.run(l, r) == Reference().run(l, r)));
}

TEST_CASE("状態: 鳴らしながら別のスレッドで読み込んでも、最後の値に落ち着く") {
    const Signal l = noise(43, 64), r = noise(44, 64);
    Host h;
    std::atomic<bool> isDone{false};
    bool isOk = true;
    std::thread loader([&] {
        for (int i = 0; i < 2000; ++i) {
            isOk = load(*h.plugin, stateOf(30, 100, 2)) == kResultOk && isOk;
            isOk = load(*h.plugin, stateOf(700, 60, 1)) == kResultOk && isOk;
        }
        isDone = true;
    });
    while (!isDone) h.run(l, r);
    loader.join();
    CHECK(isOk);
    h.run(l, r);
    h.plugin->setProcessing(true);
    const Signal longL = noise(45), longR = noise(46);
    CHECK((h.run(longL, longR) == directly(700, 60, 1, longL, longR)));
}
