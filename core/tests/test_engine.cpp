#include "doctest.h"

#include "rlpf/engine.h"
#include "spectrum.h"

#include <cmath>
#include <cstddef>
#include <vector>

using rlpf::Engine;

TEST_CASE("初期値のままなら 1 kHz の正弦がほぼそのまま出る") {
    constexpr double kRate = 48000.0;
    constexpr std::size_t kSkip = 4800;  // 立ち上がりは測らない
    std::vector<float> in(kSkip + 48000);
    for (std::size_t i = 0; i < in.size(); ++i) {
        in[i] = static_cast<float>(0.5 * std::sin(2.0 * spectrum::kPi * 1000.0 / kRate * static_cast<double>(i)));
    }
    std::vector<float> left(in.size(), 9.0f), right(in.size(), 9.0f);

    Engine engine;
    engine.prepare(kRate);
    engine.process(in.data(), in.data(), left.data(), right.data(), static_cast<int>(in.size()));

    for (const std::vector<float>& out : {left, right}) {
        const std::vector<double> steady(out.begin() + kSkip, out.end());
        const double gainDb = spectrum::toDb(spectrum::amplitudeAt(steady, 1000.0, kRate) / 0.5);
        CHECK(std::fabs(gainDb) < 0.05);
    }
}
