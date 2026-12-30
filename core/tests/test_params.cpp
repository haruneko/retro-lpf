#include "doctest.h"
#include "rlpf/params.h"

#include <cmath>
#include <cstdint>
#include <limits>
#include <string>
#include <vector>

using namespace rlpf;

namespace {

constexpr double kNan = std::numeric_limits<double>::quiet_NaN();
constexpr double kInf = std::numeric_limits<double>::infinity();

struct Expected {
    std::uint32_t id;
    const char* name;
    const char* unit;
    double min, max, def;
    int steps;
    ParamCurve curve;
    bool list, saved;
};

// 実装の表を写さず DESIGN §2 から書き起こした値。うっかり変更を検出する。
const Expected kExpected[] = {
    {100, "Cutoff", "Hz", 20, 40000, 40000, 0, ParamCurve::Exponential, false, true},
    {101, "Resonance", "%", 0, 100, 0, 0, ParamCurve::Linear, false, true},
    {102, "Slope", "", 0, 2, 0, 2, ParamCurve::Linear, true, true},
};

bool near(double a, double b, double tolerance = 1e-9) { return std::fabs(a - b) <= tolerance; }

struct Typed {
    std::string text;
    double value;
};

void checkReadable(ParamId id, const std::vector<Typed>& cases) {
    for (const Typed& c : cases) {
        CAPTURE(static_cast<std::uint32_t>(id));
        CAPTURE(c.text);
        double plain = kNan;
        CHECK(textToPlain(id, c.text, plain));
        CHECK(plain == c.value);
        CHECK_FALSE(std::signbit(plain));
    }
}

void checkUnreadable(ParamId id, const std::vector<std::string>& texts) {
    for (const std::string& text : texts) {
        CAPTURE(static_cast<std::uint32_t>(id));
        CAPTURE(text);
        double plain = 7.0;
        CHECK_FALSE(textToPlain(id, text, plain));
        CHECK(plain == 7.0);
    }
}

void checkRoundTrip(ParamId id, double plain) {
    for (bool withUnit : {true, false}) {
        const std::string text = plainToText(id, plain, withUnit);
        CAPTURE(text);
        double back = -1.0;
        REQUIRE(textToPlain(id, text, back));
        CHECK(plainToText(id, back, withUnit) == text);
    }
}

}  // namespace

TEST_CASE("R1 params: 表が設計の固定値と一致する") {
    REQUIRE(paramTable().size() == sizeof(kExpected) / sizeof(kExpected[0]));
    std::size_t i = 0;
    for (const Expected& e : kExpected) {
        CAPTURE(e.id);
        const ParamInfo& p = paramTable()[i++];
        REQUIRE(p.name != nullptr);
        CHECK(static_cast<std::uint32_t>(p.id) == e.id);
        CHECK(std::string(p.name) == e.name);
        CHECK(std::string(p.unit) == e.unit);
        CHECK(p.minPlain == e.min);
        CHECK(p.maxPlain == e.max);
        CHECK(p.defaultPlain == e.def);
        CHECK(p.stepCount == e.steps);
        CHECK(p.curve == e.curve);
        CHECK(p.isList == e.list);
        CHECK(p.isSaved == e.saved);
        CHECK(findParam(e.id) == &p);
    }
}

TEST_CASE("R1 params: 未知の ID") {
    for (std::uint32_t id : {0u, 99u, 103u, 0xffffffffu}) {
        CAPTURE(id);
        CHECK(findParam(id) == nullptr);
        const ParamId unknown = static_cast<ParamId>(id);
        double plain = 7.0;
        CHECK(clampPlain(unknown, 1.0) == 0.0);
        CHECK(normalizedToPlain(unknown, 1.0) == 0.0);
        CHECK(plainToNormalized(unknown, 1.0) == 0.0);
        CHECK(plainToText(unknown, 1.0).empty());
        CHECK_FALSE(textToPlain(unknown, "1", plain));
        CHECK(plain == 7.0);
    }
}

TEST_CASE("R2 params: 正規化値と実値の往復") {
    for (const ParamInfo& p : paramTable()) {
        CAPTURE(static_cast<std::uint32_t>(p.id));
        CHECK(normalizedToPlain(p.id, 0.0) == p.minPlain);
        CHECK(normalizedToPlain(p.id, 1.0) == p.maxPlain);
        CHECK(plainToNormalized(p.id, p.minPlain) == 0.0);
        CHECK(plainToNormalized(p.id, p.maxPlain) == 1.0);
        if (p.stepCount > 0) {
            for (int s = 0; s <= p.stepCount; ++s) {
                CAPTURE(s);
                CHECK(normalizedToPlain(p.id, plainToNormalized(p.id, s)) == s);
            }
        } else {
            for (int i = 0; i <= 1000; ++i) {
                const double n = i / 1000.0;
                CAPTURE(n);
                CHECK(near(plainToNormalized(p.id, normalizedToPlain(p.id, n)), n));
            }
        }
    }
}

TEST_CASE("R2 params: 範囲外と非数") {
    for (const ParamInfo& p : paramTable()) {
        CAPTURE(static_cast<std::uint32_t>(p.id));
        CHECK(clampPlain(p.id, -1e6) == p.minPlain);
        CHECK(clampPlain(p.id, 1e6) == p.maxPlain);
        CHECK(clampPlain(p.id, -kInf) == p.minPlain);
        CHECK(clampPlain(p.id, kInf) == p.maxPlain);
        CHECK(clampPlain(p.id, kNan) == p.defaultPlain);
        CHECK(clampPlain(p.id, p.defaultPlain) == p.defaultPlain);
        CHECK(normalizedToPlain(p.id, -0.1) == p.minPlain);
        CHECK(normalizedToPlain(p.id, 1.1) == p.maxPlain);
        CHECK(normalizedToPlain(p.id, kNan) == p.defaultPlain);
        CHECK(plainToNormalized(p.id, -1e6) == 0.0);
        CHECK(plainToNormalized(p.id, 1e6) == 1.0);
        CHECK(plainToNormalized(p.id, kNan) == plainToNormalized(p.id, p.defaultPlain));
    }
}

TEST_CASE("R2 params: カーブと段の境目") {
    CHECK(near(normalizedToPlain(ParamId::Cutoff, 0.5), 20.0 * std::sqrt(2000.0)));
    CHECK(near(normalizedToPlain(ParamId::Cutoff, 0.25), 20.0 * std::pow(2000.0, 0.25)));
    CHECK(near(normalizedToPlain(ParamId::Resonance, 0.25), 25.0));
    CHECK(clampPlain(ParamId::Slope, 0.4) == 0.0);
    CHECK(clampPlain(ParamId::Slope, 0.6) == 1.0);
    // 段は正規化値を等分する(VST3 の段階値と同じ割り方)。
    CHECK(normalizedToPlain(ParamId::Slope, 0.333) == 0.0);
    CHECK(normalizedToPlain(ParamId::Slope, 0.334) == 1.0);
    CHECK(normalizedToPlain(ParamId::Slope, 0.666) == 1.0);
    CHECK(normalizedToPlain(ParamId::Slope, 0.667) == 2.0);
}

TEST_CASE("R3 params: 文字列化") {
    struct Shown {
        double hz;
        const char* withUnit;
        const char* bare;
    };
    for (const Shown& s : std::vector<Shown>{{20, "20.0 Hz", "20.0"},
                                             {99.94, "99.9 Hz", "99.9"},
                                             {99.96, "100 Hz", "100"},
                                             {632, "632 Hz", "632"},
                                             {999.4, "999 Hz", "999"},
                                             {999.7, "1.00 kHz", "1000"},
                                             {1000, "1.00 kHz", "1000"},
                                             {1250, "1.25 kHz", "1250"},
                                             {9994, "9.99 kHz", "9994"},
                                             {9996, "10.0 kHz", "9996"},
                                             {12500, "12.5 kHz", "12500"},
                                             {40000, "40.0 kHz", "40000"},
                                             {99999, "40.0 kHz", "40000"}}) {
        CAPTURE(s.hz);
        CHECK(plainToText(ParamId::Cutoff, s.hz) == s.withUnit);
        CHECK(plainToText(ParamId::Cutoff, s.hz, false) == s.bare);
    }
    CHECK(plainToText(ParamId::Resonance, 50) == "50.0 %");
    CHECK(plainToText(ParamId::Resonance, 50, false) == "50.0");
    CHECK(plainToText(ParamId::Resonance, -0.0) == "0.0 %");
    const char* slopes[] = {"-12 dB", "-18 dB", "-24 dB"};
    for (int i = 0; i < 3; ++i) {
        CHECK(plainToText(ParamId::Slope, i) == slopes[i]);
        CHECK(plainToText(ParamId::Slope, i, false) == slopes[i]);
    }
}

TEST_CASE("R3 params: 表示した文字列を読み戻すと同じ表示になる") {
    for (const ParamInfo& p : paramTable()) {
        CAPTURE(static_cast<std::uint32_t>(p.id));
        const int points = p.stepCount > 0 ? p.stepCount : 2000;
        for (int i = 0; i <= points; ++i) {
            checkRoundTrip(p.id, normalizedToPlain(p.id, static_cast<double>(i) / points));
        }
    }
    for (double hz : {99.94, 99.95, 99.96, 999.4, 999.5, 999.7, 9994.0, 9995.0, 9996.0}) {
        CAPTURE(hz);
        checkRoundTrip(ParamId::Cutoff, hz);
    }
}

// ここから下は DESIGN §2 の「読み方の表」。
TEST_CASE("R3 params: 文字の読み方: Cutoff") {
    checkReadable(ParamId::Cutoff,
                  {{"1000", 1000}, {"1k", 1000}, {"1 kHz", 1000}, {"１ｋＨｚ", 1000},
                   {"1000hz", 1000}, {"1.25 kHz", 1250}, {".5k", 500}, {"+440", 440},
                   {"\t4 4 0　Ｈｚ ", 440},
                   // 範囲の外は近いほうの端
                   {"5", 20}, {"0", 20}, {"-3", 20}, {"99999", 40000}, {"50k", 40000},
                   // マイナスに見える 5 文字: − ー ‐ – —
                   {"\u22123", 20}, {"\u30FC3", 20}, {"\u20103", 20}, {"\u20133", 20},
                   {"\u20143", 20}});
    checkUnreadable(ParamId::Cutoff,
                    {"", "  ", "　", "abc", "k", "hz", "khz", "1e3", "1,000", "1 khz x", "1 %",
                     "1kk", "1k hz hz", "nan", "inf", "0x10", "1.2.3", "+-3", ".", "-", "三"});
}

TEST_CASE("R3 params: 文字の読み方: Resonance") {
    checkReadable(ParamId::Resonance,
                  {{"50", 50}, {"50 %", 50}, {"５０％", 50}, {"12.34", 12.34}, {"-1", 0},
                   {"-0", 0}, {"150", 100}});
    checkUnreadable(ParamId::Resonance, {"", "%", "50 hz", "50%%", "1e1", "1,5"});
}

TEST_CASE("R3 params: 文字の読み方: Slope") {
    checkReadable(ParamId::Slope, {{"-12 dB", 0}, {"12", 0}, {"-18", 1}, {"24db", 2}, {"２４", 2},
                                   {"ー１８ｄＢ", 1}});
    checkUnreadable(ParamId::Slope, {"", "6", "-6 dB", "13", "db", "-", "--12", "12dbdb", "12.0"});
}

TEST_CASE("R3 params: 桁が多すぎる数と壊れた文字") {
    checkReadable(ParamId::Cutoff,
                  {{std::string(400, '9'), 40000}, {"-" + std::string(400, '9') + "k", 20},
                   {"0." + std::string(400, '0') + "1", 20}});
    checkUnreadable(ParamId::Cutoff, {"\xEF", "\xEF\xBC", "1\xFF", std::string("1\0", 2)});
}
