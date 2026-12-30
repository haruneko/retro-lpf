#pragma once
#include <atomic>

#include "public.sdk/source/vst/vstsinglecomponenteffect.h"

namespace rlpf {

// 技術検証用。音を素通しし、つまみ Level で音量だけ変える。
class Plugin : public Steinberg::Vst::SingleComponentEffect {
public:
    static Steinberg::FUnknown* create(void*);
    Steinberg::tresult PLUGIN_API initialize(Steinberg::FUnknown* context) override;
    Steinberg::tresult PLUGIN_API setBusArrangements(
        Steinberg::Vst::SpeakerArrangement* inputs, Steinberg::int32 numIns,
        Steinberg::Vst::SpeakerArrangement* outputs, Steinberg::int32 numOuts) override;
    Steinberg::tresult PLUGIN_API process(Steinberg::Vst::ProcessData& data) override;
    Steinberg::tresult PLUGIN_API setState(Steinberg::IBStream* state) override;
    Steinberg::tresult PLUGIN_API getState(Steinberg::IBStream* state) override;

private:
    std::atomic<float> level_{1.0f};
};

}  // namespace rlpf
