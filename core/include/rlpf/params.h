#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <string_view>

namespace rlpf {

// ID・範囲・カーブ・段階は公開後に変えない(既存の曲が開けなくなる)。
enum class ParamId : std::uint32_t { Cutoff = 100, Resonance = 101, Slope = 102 };

// 選択肢の番号。実値としてそのまま保存される。
enum class Slope { Db12 = 0, Db18 = 1, Db24 = 2 };

enum class ParamCurve { Linear, Exponential };

struct ParamInfo {
    ParamId id;
    const char* name;
    const char* unit;  // 無ければ空文字列
    double minPlain;
    double maxPlain;
    double defaultPlain;
    int stepCount;     // VST3 と同じ数え方: 0 = 連続、n = n + 1 個の値
    ParamCurve curve;
    bool isList;       // 値に名前が付いた選択肢か
};

inline constexpr int kParamCount = 3;

const std::array<ParamInfo, kParamCount>& paramTable() noexcept;

// 未知の ID なら nullptr。ホストや保存データの生の値をそのまま渡せる。
const ParamInfo* findParam(std::uint32_t id) noexcept;
inline const ParamInfo* findParam(ParamId id) noexcept {
    return findParam(static_cast<std::uint32_t>(id));
}

// ここから 3 つはオーディオスレッドから呼べる。未知の ID には 0 を返す。
// 範囲外は丸め、非数は初期値にする。段階のあるものは、clampPlain は最も近い段に、
// normalizedToPlain は 0〜1 を段の数で等分して(VST3 の決まり)段にする。
double clampPlain(ParamId id, double plain) noexcept;
double normalizedToPlain(ParamId id, double normalized) noexcept;
double plainToNormalized(ParamId id, double plain) noexcept;

// 以下はメモリを確保しうるので、オーディオスレッドから呼ばない。文字列は UTF-8。
// withUnit = false は、数値の入力欄に最初に入れる文字(Cutoff は常に Hz)。
std::string plainToText(ParamId id, double plain, bool withUnit = true);
// 読み方は DESIGN §2。範囲外は丸める。読めなければ false を返し plain を変えない。
bool textToPlain(ParamId id, std::string_view utf8, double& plain);

}  // namespace rlpf
