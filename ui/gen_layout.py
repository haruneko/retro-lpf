#!/usr/bin/env python3
"""ui/mock.html の JSON から plugin/gui/layout_generated.h と plugin/resource/editor.uidesc を作る。

使い方: python3 ui/gen_layout.py
"""
import json
import re
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
HEADER = "plugin/gui/layout_generated.h"
UIDESC = "plugin/resource/editor.uidesc"

NUM, STR = "double", "const char*"
# 種類ごとの項目。並びは生成する構造体の並びでもある。
FIELDS = {
    "title": {"x": NUM, "y": NUM, "size": NUM, "solid": STR, "striped": STR},
    "louver": {"x": NUM, "y": NUM, "w": NUM, "lines": NUM, "pitch": NUM},
    "panel": {"x": NUM, "y": NUM, "w": NUM, "h": NUM, "label": STR},
    "knob": {"param": NUM, "x": NUM, "y": NUM, "w": NUM, "h": NUM, "label": STR},
    "push": {"param": NUM, "value": NUM, "x": NUM, "y": NUM, "w": NUM, "h": NUM, "label": STR},
    "hint": {"x": NUM, "y": NUM, "size": NUM, "text": STR},
}
INTEGERS = {"param", "value", "lines"}


class LayoutError(Exception):
    pass


def is_number(v):
    return isinstance(v, (int, float)) and not isinstance(v, bool)


def check(data):
    """書き間違いを黙って通さない。"""
    if set(data) != {"width", "height", "lowerY", "font", "colors", "entry", "items"}:
        raise LayoutError(f"最上位の項目が違う: {sorted(data)}")
    if not all(is_number(data[k]) for k in ("width", "height", "lowerY")):
        raise LayoutError("width、height、lowerY は数")
    entry = data["entry"]
    if not isinstance(entry, dict) or set(entry) != {"w", "h", "size"} or not all(map(is_number, entry.values())):
        raise LayoutError(f"entry は w、h、size の数: {entry}")
    for name, value in data["colors"].items():
        if not re.fullmatch(r"#[0-9a-fA-F]{6}", value):
            raise LayoutError(f"色は #rrggbb で書く: {name} = {value}")
    params = set()
    for item in data["items"]:
        fields = FIELDS.get(item.get("type"))
        if fields is None:
            raise LayoutError(f"知らない種類: {item}")
        if set(item) - {"type"} != set(fields):
            raise LayoutError(f"項目の過不足: {item}")
        for key, kind in fields.items():
            ok = is_number(item[key]) if kind == NUM else isinstance(item[key], str)
            if not ok or (key in INTEGERS and not isinstance(item[key], int)):
                raise LayoutError(f"{key} の型が違う: {item}")
        if "param" in item:
            # 1 つのパラメータに、値ごとの押しボタンが並ぶことがある
            pair = (item["param"], item.get("value"))
            if pair in params:
                raise LayoutError(f"同じ param と value の組が 2 つある: {item}")
            params.add(pair)
    return data


def read_layout(html):
    found = re.search(r'<script type="application/json" id="rlpf-layout">(.*?)</script>', html, re.S)
    if not found:
        raise LayoutError("rlpf-layout の JSON が無い")
    return check(json.loads(found.group(1)))


def literal(value):
    if isinstance(value, str):
        return '"' + value.replace("\\", "\\\\").replace('"', '\\"') + '"'
    return f"{value:g}"


def make_header(data):
    out = [
        "// ui/gen_layout.py が ui/mock.html から作る。手で直さない。",
        "#pragma once",
        "",
        "#include <cstdint>",
        "",
        "namespace rlpf::gui::layout {",
        "",
        "struct Color {",
        "    std::uint8_t r, g, b;",
        "};",
        "",
        f"inline constexpr double kWidth = {literal(data['width'])};",
        f"inline constexpr double kHeight = {literal(data['height'])};",
        f"inline constexpr double kLowerY = {literal(data['lowerY'])};",
        f"inline constexpr char kFont[] = {literal(data['font'])};",
        "",
        "namespace color {",
    ]
    for name, value in data["colors"].items():
        r, g, b = (value[i : i + 2].lower() for i in (1, 3, 5))
        out.append(f"inline constexpr Color {name}{{0x{r}, 0x{g}, 0x{b}}};")
    out += ["}  // namespace color", ""]
    for kind, fields in FIELDS.items():
        name = kind.capitalize()
        out.append(f"struct {name} {{")
        for key, ctype in fields.items():
            ctype = "int" if key in INTEGERS else ctype
            out.append(f"    {ctype} {key};")
        out += ["};", f"inline constexpr {name} k{name}[] = {{"]
        for item in data["items"]:
            if item["type"] == kind:
                out.append("    {" + ", ".join(literal(item[key]) for key in fields) + "},")
        out += ["};", ""]
    out += [
        "// 数値の入力欄が出る場所。つまみの値の表示にちょうど重なる。",
        f"inline constexpr double kEntryTextSize = {literal(data['entry']['size'])};",
        "struct EntryRect {",
        "    int param;",
        "    double x;",
        "    double y;",
        "    double w;",
        "    double h;",
        "};",
        "inline constexpr EntryRect kEntryRect[] = {",
    ]
    for item in data["items"]:
        if item["type"] == "knob":
            values = (item["param"], *entry_rect(item, data["entry"]))
            out.append("    {" + ", ".join(map(literal, values)) + "},")
    out += ["};", "", "}  // namespace rlpf::gui::layout", ""]
    return "\n".join(out)


def view_area(item):
    """部品の絵が届く範囲(目盛り、ラベル、ランプを含む)。描画はこの中に切り取られる。"""
    x, y, w, h = (item[k] for k in "xywh")
    if item["type"] == "knob":
        return x - 8, y, w + 16, h + 34  # 値の基線は y + h + 30。文字が下へ出る分を足す
    return x - 2, y - 2, w + 84, h + 4  # 名前はランプの右、x + w + 34 から


def entry_rect(item, entry):
    """mock.html の entryRect と同じ式。"""
    x = item["x"] + item["w"] / 2 - entry["w"] / 2
    return x, item["y"] + item["h"] + 17, entry["w"], entry["h"]


def make_uidesc(data):
    def pair(a, b):
        return f"{literal(a)}, {literal(b)}"

    size = pair(data["width"], data["height"])
    controls = [i for i in data["items"] if "param" in i]
    children = {
        "background": {
            "attributes": {"custom-view-name": "background", "origin": "0, 0", "size": size}
        }
    }
    for item in controls:
        x, y, w, h = view_area(item)
        value = f".{item['value']}" if "value" in item else ""
        children[f"{item['type']}.{item['param']}{value}"] = {
            "attributes": {
                "custom-view-name": item["type"] + value,
                "control-tag": f"param.{item['param']}",
                "origin": pair(x, y),
                "size": pair(w, h),
            }
        }
    root = {
        "version": "1",
        "control-tags": {f"param.{i['param']}": str(i["param"]) for i in controls},
        "templates": {
            "view": {
                "attributes": {
                    "class": "CViewContainer",
                    "origin": "0, 0",
                    "size": size,
                    "transparent": "true",
                },
                "children": children,
            }
        },
    }
    return json.dumps({"vstgui-ui-description": root}, indent=2, ensure_ascii=False) + "\n"


def generate(html):
    data = read_layout(html)
    return {HEADER: make_header(data), UIDESC: make_uidesc(data)}


def main():
    try:
        files = generate((REPO / "ui/mock.html").read_text(encoding="utf-8"))
    except LayoutError as e:
        sys.exit(f"mock.html: {e}")
    for path, text in files.items():
        with open(REPO / path, "w", encoding="utf-8", newline="\n") as f:
            f.write(text)
        print(path)


if __name__ == "__main__":
    main()
