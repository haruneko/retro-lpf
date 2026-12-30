#include "rlpf/engine.h"

#include "filter.h"
#include "halfband.h"
#include "tuning.h"

namespace rlpf {

// 仮。中身は段階 4 で作る。
struct Engine::Impl {};

int Engine::tailSamplesFor(double) noexcept { return 0; }

Engine::Engine() : impl_(std::make_unique<Impl>()) {}
Engine::~Engine() = default;

void Engine::prepare(double) {}
void Engine::reset() {}
void Engine::setParam(ParamId, double) {}

void Engine::process(const float* inL, const float* inR, float* outL, float* outR, int numSamples) {
    for (int i = 0; i < numSamples; ++i) {
        // 同じ場所でもよいように、左右とも読んでから書く
        const float left = inL ? inL[i] : 0.0f;
        const float right = inR ? inR[i] : 0.0f;
        outL[i] = left;
        if (outR) outR[i] = right;
    }
}

bool Engine::isSilent() const noexcept { return false; }

}  // namespace rlpf
