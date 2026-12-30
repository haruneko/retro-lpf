#pragma once
#include "pluginterfaces/base/funknown.h"

namespace rlpf {

// 公開後は変えない。変えると既存の曲が開けなくなる(REQUIREMENTS「配布」)。
static const Steinberg::FUID kPluginUid(0xF4C5B87F, 0xE8A04508, 0x99304E2B, 0xAF5404C6);

}  // namespace rlpf
