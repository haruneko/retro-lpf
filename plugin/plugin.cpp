#include "plugin.h"

#include "base/source/fstreamer.h"
#include "pluginterfaces/base/ustring.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"

using namespace Steinberg;
using namespace Steinberg::Vst;

namespace rlpf {

namespace {
constexpr ParamID kLevel = 0;
}

FUnknown* Plugin::create(void*) { return static_cast<IAudioProcessor*>(new Plugin); }

tresult PLUGIN_API Plugin::initialize(FUnknown* context) {
    const tresult result = SingleComponentEffect::initialize(context);
    if (result != kResultOk) return result;
    addAudioInput(STR16("In"), SpeakerArr::kStereo);
    addAudioOutput(STR16("Out"), SpeakerArr::kStereo);
    parameters.addParameter(STR16("Level"), nullptr, 0, 1.0, ParameterInfo::kCanAutomate, kLevel);
    return kResultOk;
}

tresult PLUGIN_API Plugin::setBusArrangements(SpeakerArrangement* inputs, int32 numIns,
                                              SpeakerArrangement* outputs, int32 numOuts) {
    if (numIns != 1 || numOuts != 1 || inputs[0] != outputs[0]) return kResultFalse;
    if (inputs[0] != SpeakerArr::kMono && inputs[0] != SpeakerArr::kStereo) return kResultFalse;
    return SingleComponentEffect::setBusArrangements(inputs, numIns, outputs, numOuts);
}

tresult PLUGIN_API Plugin::process(ProcessData& data) {
    if (data.inputParameterChanges) {
        for (int32 i = 0; i < data.inputParameterChanges->getParameterCount(); ++i) {
            IParamValueQueue* q = data.inputParameterChanges->getParameterData(i);
            if (!q || q->getParameterId() != kLevel || q->getPointCount() <= 0) continue;
            int32 offset = 0;
            ParamValue value = 0.0;
            if (q->getPoint(q->getPointCount() - 1, offset, value) == kResultTrue)
                level_ = static_cast<float>(value);
        }
    }
    if (data.numSamples <= 0 || data.numInputs < 1 || data.numOutputs < 1) return kResultOk;
    AudioBusBuffers& in = data.inputs[0];
    AudioBusBuffers& out = data.outputs[0];
    const float level = level_;
    for (int32 ch = 0; ch < out.numChannels; ++ch)
        for (int32 i = 0; i < data.numSamples; ++i)
            out.channelBuffers32[ch][i] =
                ch < in.numChannels ? in.channelBuffers32[ch][i] * level : 0.0f;
    out.silenceFlags = in.silenceFlags;
    return kResultOk;
}

tresult PLUGIN_API Plugin::setState(IBStream* state) {
    IBStreamer s(state, kLittleEndian);
    float level = 1.0f;
    if (!s.readFloat(level) || !(level >= 0.0f && level <= 1.0f)) return kResultFalse;
    level_ = level;
    setParamNormalized(kLevel, level);
    return kResultOk;
}

tresult PLUGIN_API Plugin::getState(IBStream* state) {
    IBStreamer s(state, kLittleEndian);
    return s.writeFloat(static_cast<float>(getParamNormalized(kLevel))) ? kResultOk : kResultFalse;
}

}  // namespace rlpf
