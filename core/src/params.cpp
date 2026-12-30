#include "rlpf/params.h"

namespace rlpf {

// 仮。中身は段階 1+2 で作る。
const std::array<ParamInfo, kParamCount>& paramTable() noexcept {
    static constexpr std::array<ParamInfo, kParamCount> kTable{};
    return kTable;
}
const ParamInfo* findParam(std::uint32_t) noexcept { return nullptr; }
double clampPlain(ParamId, double) noexcept { return 0.0; }
double normalizedToPlain(ParamId, double) noexcept { return 0.0; }
double plainToNormalized(ParamId, double) noexcept { return 0.0; }
std::string plainToText(ParamId, double, bool) { return {}; }
bool textToPlain(ParamId, std::string_view, double&) { return false; }

}  // namespace rlpf
