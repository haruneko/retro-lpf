#pragma once

// 時間を測る小道具。テスト専用。

#include <chrono>
#include <cstdlib>

#ifdef _MSC_VER
#pragma warning(disable : 4996)  // getenv
#endif

// 時間の合否は、環境変数 RLPF_TIMING=1 を付けた時だけ見る(Release のビルドで使う)。
inline bool isTimingJudged() {
    const char* value = std::getenv("RLPF_TIMING");
    return value && value[0] == '1';
}

class Stopwatch {
public:
    double seconds() const {
        return std::chrono::duration<double>(std::chrono::steady_clock::now() - start_).count();
    }

private:
    std::chrono::steady_clock::time_point start_ = std::chrono::steady_clock::now();
};
