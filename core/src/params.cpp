#include "rlpf/params.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <limits>
#include <system_error>

namespace rlpf {

namespace {

constexpr std::array<ParamInfo, kParamCount> kTable{{
    // ID, 名前, 単位, 最小, 最大, 初期値, 段階, カーブ, 選択肢, 保存
    {ParamId::Cutoff, "Cutoff", "Hz", 20, 40000, 40000, 0, ParamCurve::Exponential, false, true},
    {ParamId::Resonance, "Resonance", "%", 0, 100, 0, 0, ParamCurve::Linear, false, true},
    {ParamId::Slope, "Slope", "", 0, 2, 0, 2, ParamCurve::Linear, true, true},
}};

constexpr std::array<std::string_view, 3> kSlopeDb{"12", "18", "24"};

double clampTo(const ParamInfo& p, double plain) noexcept {
    if (std::isnan(plain)) return p.defaultPlain;
    const double v = std::clamp(plain, p.minPlain, p.maxPlain);
    return p.stepCount > 0 ? std::floor(v + 0.5) : v;
}

// ホストのロケールで小数点が変わらないよう、printf と strtod は使わない。
std::string formatFixed(double value, int decimals) {
    std::array<char, 32> buffer{};
    const auto result = std::to_chars(buffer.data(), buffer.data() + buffer.size(), value,
                                      std::chars_format::fixed, decimals);
    return std::string(buffer.data(), result.ptr);
}

// 段は、丸めた後の値で選ぶ(999.7 は 1000 Hz でなく 1.00 kHz)。
std::string cutoffText(double hz, bool withUnit) {
    if (hz < 99.95) return formatFixed(hz, 1) + (withUnit ? " Hz" : "");
    if (!withUnit) return formatFixed(hz, 0);
    if (hz < 999.5) return formatFixed(hz, 0) + " Hz";
    return formatFixed(hz / 1000.0, hz < 9995.0 ? 2 : 1) + " kHz";
}

char lower(char c) noexcept { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; }

bool isContinuation(char c) noexcept { return (static_cast<unsigned char>(c) & 0xC0) == 0x80; }

// 全角とマイナスに見える文字を半角に揃え、空白を捨て、英字を小文字にする。
// 揃える対象でない文字(壊れた UTF-8 など)はそのまま残す。
std::string simplify(std::string_view utf8) {
    std::string out;
    for (std::size_t i = 0; i < utf8.size(); ++i) {
        char c = utf8[i];
        // 揃える対象は、どれも 3 バイトの文字
        if ((static_cast<unsigned char>(c) & 0xF0) == 0xE0 && i + 2 < utf8.size() &&
            isContinuation(utf8[i + 1]) && isContinuation(utf8[i + 2])) {
            const int code = (c & 0x0F) << 12 | (utf8[i + 1] & 0x3F) << 6 | (utf8[i + 2] & 0x3F);
            if (code >= 0xFF01 && code <= 0xFF5E) {
                c = static_cast<char>(code - 0xFEE0);
            } else if (code == 0x2212 || code == 0x30FC || code == 0x2010 || code == 0x2013 ||
                       code == 0x2014) {
                c = '-';
            } else if (code == 0x3000) {
                c = ' ';
            } else {
                out += utf8.substr(i, 3);
                i += 2;
                continue;
            }
            i += 2;
        }
        if (c != ' ' && c != '\t') out += lower(c);
    }
    return out;
}

// [+-](数字列[.数字列] | .数字列) だけを読む。from_chars は指数表記や inf も読むので、先に形を確かめる。
bool parseNumber(std::string_view text, double& value) noexcept {
    double sign = 1.0;
    if (!text.empty() && (text.front() == '+' || text.front() == '-')) {
        sign = text.front() == '-' ? -1.0 : 1.0;
        text.remove_prefix(1);
    }
    const std::size_t point = std::min(text.find('.'), text.size());
    const std::string_view whole = text.substr(0, point);
    const std::string_view fraction = text.substr(std::min(point + 1, text.size()));
    const auto isDigits = [](std::string_view s) {
        return s.find_first_not_of("0123456789") == std::string_view::npos;
    };
    if ((whole.empty() && fraction.empty()) || !isDigits(whole) || !isDigits(fraction)) return false;
    double v = 0.0;
    const auto result =
        std::from_chars(text.data(), text.data() + text.size(), v, std::chars_format::fixed);
    if (result.ec == std::errc::result_out_of_range) {
        // 型からはみ出すのは、大きすぎる時と、0 に近すぎる時
        const bool isHuge = whole.find_first_not_of('0') != std::string_view::npos;
        v = isHuge ? std::numeric_limits<double>::infinity() : 0.0;
    }
    value = sign * v;
    return true;
}

// 末尾が unit なら外す。
bool removeSuffix(std::string_view& text, std::string_view unit) noexcept {
    if (text.size() < unit.size() || text.substr(text.size() - unit.size()) != unit) return false;
    text.remove_suffix(unit.size());
    return true;
}

}  // namespace

const std::array<ParamInfo, kParamCount>& paramTable() noexcept { return kTable; }

const ParamInfo* findParam(std::uint32_t id) noexcept {
    for (const ParamInfo& p : kTable) {
        if (static_cast<std::uint32_t>(p.id) == id) return &p;
    }
    return nullptr;
}

double clampPlain(ParamId id, double plain) noexcept {
    const ParamInfo* p = findParam(id);
    return p ? clampTo(*p, plain) : 0.0;
}

double normalizedToPlain(ParamId id, double normalized) noexcept {
    const ParamInfo* p = findParam(id);
    if (!p) return 0.0;
    if (std::isnan(normalized)) return p->defaultPlain;
    const double n = std::clamp(normalized, 0.0, 1.0);
    if (p->stepCount > 0) {
        return p->minPlain + std::min<double>(p->stepCount, std::floor(n * (p->stepCount + 1)));
    }
    if (p->curve == ParamCurve::Exponential) {
        return clampTo(*p, p->minPlain * std::pow(p->maxPlain / p->minPlain, n));
    }
    return p->minPlain + n * (p->maxPlain - p->minPlain);
}

double plainToNormalized(ParamId id, double plain) noexcept {
    const ParamInfo* p = findParam(id);
    if (!p) return 0.0;
    const double v = clampTo(*p, plain);
    if (p->curve == ParamCurve::Exponential) {
        return std::log(v / p->minPlain) / std::log(p->maxPlain / p->minPlain);
    }
    return (v - p->minPlain) / (p->maxPlain - p->minPlain);
}

std::string plainToText(ParamId id, double plain, bool withUnit) {
    const ParamInfo* p = findParam(id);
    if (!p) return {};
    const double v = clampTo(*p, plain);
    switch (id) {
        case ParamId::Cutoff: return cutoffText(v, withUnit);
        case ParamId::Resonance: return formatFixed(std::fabs(v), 1) + (withUnit ? " %" : "");
        case ParamId::Slope: break;
    }
    return "-" + std::string(kSlopeDb[static_cast<std::size_t>(v)]) + " dB";
}

bool textToPlain(ParamId id, std::string_view utf8, double& plain) {
    const ParamInfo* p = findParam(id);
    if (!p) return false;
    const std::string simplified = simplify(utf8);
    std::string_view text = simplified;
    if (id == ParamId::Slope) {
        removeSuffix(text, "db");
        if (!text.empty() && text.front() == '-') text.remove_prefix(1);
        const auto found = std::find(kSlopeDb.begin(), kSlopeDb.end(), text);
        if (found == kSlopeDb.end()) return false;
        plain = static_cast<double>(found - kSlopeDb.begin());
        return true;
    }
    double scale = 1.0;
    if (id == ParamId::Cutoff) {
        // 長い順に、1 回だけ外す
        if (removeSuffix(text, "khz")) {
            scale = 1000.0;
        } else if (!removeSuffix(text, "hz") && removeSuffix(text, "k")) {
            scale = 1000.0;
        }
    } else {
        removeSuffix(text, "%");
    }
    double value = 0.0;
    if (!parseNumber(text, value)) return false;
    plain = clampTo(*p, value * scale) + 0.0;  // -0 を 0 にする
    return true;
}

}  // namespace rlpf
