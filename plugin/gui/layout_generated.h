// ui/gen_layout.py が ui/mock.html から作る。手で直さない。
#pragma once

#include <cstdint>

namespace rlpf::gui::layout {

struct Color {
    std::uint8_t r, g, b;
};

inline constexpr double kWidth = 600;
inline constexpr double kHeight = 276;
inline constexpr double kLowerY = 252;
inline constexpr char kFont[] = "Tahoma";

namespace color {
inline constexpr Color body{0xd8, 0xd0, 0xc0};
inline constexpr Color bodyLight{0xeb, 0xe5, 0xd9};
inline constexpr Color bodyShade{0xa3, 0x9b, 0x8c};
inline constexpr Color panel{0xcb, 0xc3, 0xb4};
inline constexpr Color lower{0xbc, 0xb8, 0xb0};
inline constexpr Color groove{0x5a, 0x55, 0x4d};
inline constexpr Color print{0x3a, 0x41, 0x56};
inline constexpr Color printSoft{0x66, 0x6c, 0x7c};
inline constexpr Color faded{0xa1, 0x9a, 0x8d};
inline constexpr Color knob{0x4a, 0x4d, 0x55};
inline constexpr Color knobEdge{0x2f, 0x32, 0x39};
inline constexpr Color knobOff{0xb8, 0xb1, 0xa3};
inline constexpr Color knobOffEdge{0xaa, 0xa3, 0x95};
inline constexpr Color pointer{0xf2, 0xed, 0xe2};
inline constexpr Color button{0xb8, 0x9c, 0x70};
inline constexpr Color buttonShade{0x8d, 0x75, 0x50};
inline constexpr Color buttonLight{0xd3, 0xbb, 0x93};
inline constexpr Color slot{0x26, 0x28, 0x2e};
inline constexpr Color slotText{0xe6, 0xdc, 0xc6};
inline constexpr Color ledOff{0x5b, 0x3a, 0x35};
inline constexpr Color ledOn{0xff, 0x4a, 0x30};
}  // namespace color

struct Title {
    double x;
    double y;
    double size;
    const char* solid;
    const char* striped;
};
inline constexpr Title kTitle[] = {
    {24, 46, 26, "Retro-", "LPF"},
};

struct Louver {
    double x;
    double y;
    double w;
    int lines;
    double pitch;
};
inline constexpr Louver kLouver[] = {
    {328, 20, 248, 6, 6},
};

struct Panel {
    double x;
    double y;
    double w;
    double h;
    const char* label;
};
inline constexpr Panel kPanel[] = {
    {24, 72, 368, 168, "FILTER"},
    {408, 72, 168, 168, "SLOPE"},
};

struct Knob {
    int param;
    double x;
    double y;
    double w;
    double h;
    const char* label;
};
inline constexpr Knob kKnob[] = {
    {100, 70, 106, 92, 92, "Cutoff"},
    {101, 254, 106, 92, 92, "Resonance"},
};

struct Push {
    int param;
    int value;
    double x;
    double y;
    double w;
    double h;
    const char* label;
};
inline constexpr Push kPush[] = {
    {102, 0, 430, 104, 56, 24, "-12 dB"},
    {102, 1, 430, 148, 56, 24, "-18 dB"},
    {102, 2, 430, 192, 56, 24, "-24 dB"},
};

struct Hint {
    double x;
    double y;
    double size;
    const char* text;
};
inline constexpr Hint kHint[] = {
    {300, 266, 11, "Drag / Wheel: adjust     Shift: fine     Double-click: reset     Right-click: type a value"},
};

// 数値の入力欄が出る場所。つまみの値の表示にちょうど重なる。
inline constexpr double kEntryTextSize = 12;
struct EntryRect {
    int param;
    double x;
    double y;
    double w;
    double h;
};
inline constexpr EntryRect kEntryRect[] = {
    {100, 78, 215, 76, 18},
    {101, 262, 215, 76, 18},
};

}  // namespace rlpf::gui::layout
