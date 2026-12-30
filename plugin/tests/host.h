#pragma once

#include <cstddef>
#include <cstdint>
#include <map>

#include "alloc_counter.h"
#include "doctest.h"
#include "plugin.h"
#include "public.sdk/source/vst/hosting/parameterchanges.h"
#include "rlpf/engine.h"
#include "signals.h"

// 接続部のテストで使う、最小のホスト役と、比べる相手。

using signals::Signal;

inline Steinberg::Vst::ParamID tag(rlpf::ParamId id) { return static_cast<Steinberg::Vst::ParamID>(id); }

// モノラルでは right を空にする。
struct Sound {
    Signal left, right;
    bool operator==(const Sound& o) const { return left == o.left && right == o.right; }
};

inline Signal noise(std::uint32_t seed, std::size_t n = 4096) { return signals::noise(0.5, n, seed + 1); }
inline Signal silence(std::size_t n) { return Signal(n, 0.0f); }

inline Sound& operator+=(Sound& a, const Sound& b) {
    a.left.insert(a.left.end(), b.left.begin(), b.left.end());
    a.right.insert(a.right.end(), b.right.begin(), b.right.end());
    return a;
}

inline Signal slice(const Signal& s, std::size_t from, std::size_t n) {
    const auto begin = s.begin() + static_cast<std::ptrdiff_t>(from);
    return Signal(begin, begin + static_cast<std::ptrdiff_t>(n));
}

// 1 ブロックずつ呼ぶホスト。inBus、outBus、data は、テストが process の前に書き換えてよい。
struct Host {
    static constexpr Steinberg::int32 kMaxBlock = 1 << 18;

    Steinberg::IPtr<rlpf::Plugin> plugin = Steinberg::owned(new rlpf::Plugin);
    int channels;
    Signal left, right, outL, outR;
    float* in[2] = {};
    float* out[2] = {};
    Steinberg::Vst::AudioBusBuffers inBus, outBus;
    Steinberg::Vst::ProcessData data;
    Steinberg::Vst::ParameterChanges changes{32};
    std::map<rlpf::ParamId, double> last;  // 最後に渡した値

    explicit Host(int numChannels = 2, double rate = 48000.0,
                  Steinberg::int32 mode = Steinberg::Vst::kRealtime)
        : channels(numChannels) {
        REQUIRE(plugin->initialize(nullptr) == Steinberg::kResultOk);
        setup(rate, mode);
        Steinberg::Vst::SpeakerArrangement arrangement =
            channels == 1 ? Steinberg::Vst::SpeakerArr::kMono : Steinberg::Vst::SpeakerArr::kStereo;
        REQUIRE(plugin->setBusArrangements(&arrangement, 1, &arrangement, 1) == Steinberg::kResultTrue);
        REQUIRE(plugin->setActive(true) == Steinberg::kResultOk);
        inBus.numChannels = outBus.numChannels = channels;
        inBus.channelBuffers32 = in;
        outBus.channelBuffers32 = out;
        data.processMode = mode;
        data.numInputs = data.numOutputs = 1;
        data.inputs = &inBus;
        data.outputs = &outBus;
        data.inputParameterChanges = &changes;
        load(noise(101, 64), noise(102, 64));
    }
    ~Host() {
        plugin->setActive(false);
        plugin->terminate();
    }

    void setup(double rate, Steinberg::int32 mode = Steinberg::Vst::kRealtime) {
        Steinberg::Vst::ProcessSetup s{mode, Steinberg::Vst::kSample32, kMaxBlock, rate};
        REQUIRE(plugin->setupProcessing(s) == Steinberg::kResultOk);
    }

    // 次に渡す音。出力は、書かれたかどうかが分かる値にしておく。モノラルでは r を使わない。
    void load(const Signal& l, const Signal& r) {
        left = l;
        right = channels == 1 ? Signal{} : r;
        outL.assign(left.size(), 99.0f);
        outR.assign(right.size(), 99.0f);
        in[0] = left.data();
        in[1] = channels == 1 ? nullptr : right.data();
        out[0] = outL.data();
        out[1] = channels == 1 ? nullptr : outR.data();
        data.numSamples = static_cast<Steinberg::int32>(l.size());
    }

    // 変更の点を 1 つ渡す。その前の点からここまでは直線になる。
    void point(Steinberg::int32 offset, rlpf::ParamId id, double normalized) {
        Steinberg::int32 index = 0;
        changes.addParameterData(tag(id), index)->addPoint(offset, normalized, index);
        last[id] = normalized;
    }
    void param(Steinberg::int32 offset, rlpf::ParamId id, double plain) {
        point(offset, id, rlpf::plainToNormalized(id, plain));
    }
    // 段。規格のとおり、1 つ手前に前の値、その位置に新しい値の 2 点で渡す。
    void jump(Steinberg::int32 offset, rlpf::ParamId id, double plain) {
        if (offset > 0) {
            const auto it = last.find(id);
            const double before = it != last.end() ? it->second : plugin->getParamNormalized(tag(id));
            point(offset - 1, id, before);
        }
        param(offset, id, plain);
    }

    void process() {
        const long before = allocationCount();
        const Steinberg::tresult result = plugin->process(data);
        CHECK(allocationCount() == before);
        CHECK(result == Steinberg::kResultOk);
        changes.clearQueue();
    }

    Sound run(const Signal& l, const Signal& r) {
        load(l, r);
        process();
        return {outL, outR};
    }

    // 音を渡さず、パラメータの変更だけを流す呼び出し。
    void flush() {
        const Steinberg::Vst::ProcessData saved = data;
        data.numSamples = data.numInputs = data.numOutputs = 0;
        data.inputs = data.outputs = nullptr;
        process();
        data = saved;
    }
};

// 期待値: 中核を直接呼んだもの。値はホストと同じく正規化値を通す。
struct Reference {
    rlpf::Engine engine;
    int channels;

    explicit Reference(int numChannels = 2, double rate = 48000.0) : channels(numChannels) {
        engine.prepare(rate);
    }
    void param(rlpf::ParamId id, double plain) {
        normalized(id, rlpf::plainToNormalized(id, plain));
    }
    void normalized(rlpf::ParamId id, double value) {
        engine.setParam(id, rlpf::normalizedToPlain(id, value));
    }
    Sound run(const Signal& l, const Signal& r) {
        const bool isMono = channels == 1;
        Sound out{Signal(l.size()), Signal(isMono ? 0 : l.size())};
        engine.process(l.data(), isMono ? nullptr : r.data(), out.left.data(),
                       isMono ? nullptr : out.right.data(), static_cast<int>(l.size()));
        return out;
    }
};
