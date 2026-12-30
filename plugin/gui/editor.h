#pragma once

#include "public.sdk/source/vst/vsteditcontroller.h"

namespace rlpf::gui {

// 画面を作る。uidesc が読めなければ nullptr(ホストの代わりの一覧に任せる)。
Steinberg::IPlugView* createEditor(Steinberg::Vst::EditController& controller);

}  // namespace rlpf::gui
