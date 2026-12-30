#include "ids.h"
#include "plugin.h"
#include "public.sdk/source/main/pluginfactory.h"

using namespace Steinberg;
using namespace Steinberg::Vst;

BEGIN_FACTORY_DEF("Hal@shurabaP", "https://github.com/haruneko/retro-lpf", "")
DEF_CLASS2(INLINE_UID_FROM_FUID(rlpf::kPluginUid), PClassInfo::kManyInstances, kVstAudioEffectClass,
           "Retro-LPF", 0, "Fx|Filter", RLPF_VERSION, kVstVersionString, rlpf::Plugin::create)
END_FACTORY
