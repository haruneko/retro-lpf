"""gen_layout.py のテスト。使い方: python3 ui/test_gen_layout.py"""
import json
import re
import unittest
from pathlib import Path

import gen_layout

REPO = Path(__file__).resolve().parent.parent
MOCK = (REPO / "ui/mock.html").read_text(encoding="utf-8")


def layout():
    return gen_layout.read_layout(MOCK)


def items(kind):
    return [i for i in layout()["items"] if i["type"] == kind]


def views(uidesc):
    return json.loads(uidesc)["vstgui-ui-description"]["templates"]["view"]


def numbers(text):
    return [float(v) for v in text.split(",")]


class GenLayoutTest(unittest.TestCase):
    def test_committed_files_are_up_to_date(self):
        for path, text in gen_layout.generate(MOCK).items():
            self.assertEqual((REPO / path).read_text(encoding="utf-8"), text, path)

    def test_colors_come_from_mock(self):
        before = gen_layout.make_header(layout())
        self.assertIn("body{0xd8, 0xd0, 0xc0}", before)
        after = gen_layout.make_header(gen_layout.read_layout(MOCK.replace("#d8d0c0", "#123aBC")))
        self.assertIn("body{0x12, 0x3a, 0xbc}", after)
        self.assertEqual(len(re.findall(r"constexpr Color \w+\{", after)), len(layout()["colors"]))

    def test_header_has_every_item(self):
        header = gen_layout.make_header(layout())
        self.assertIn("namespace rlpf::gui::layout {", header)
        self.assertIn("kWidth = 600;", header)
        self.assertIn("kHeight = 276;", header)
        self.assertIn("kLowerY = 252;", header)
        self.assertIn('{100, 70, 106, 92, 92, "Cutoff"}', header)
        self.assertIn('{101, 254, 106, 92, 92, "Resonance"}', header)
        for item in layout()["items"]:
            if "label" in item:
                self.assertIn(f'"{item["label"]}"', header)

    def test_header_has_the_value_of_each_push(self):
        header = gen_layout.make_header(layout())
        self.assertIn("struct Push {\n    int param;\n    int value;\n    double x;\n", header)
        self.assertIn(
            "inline constexpr Push kPush[] = {\n"
            '    {102, 0, 430, 104, 56, 24, "-12 dB"},\n'
            '    {102, 1, 430, 148, 56, 24, "-18 dB"},\n'
            '    {102, 2, 430, 192, 56, 24, "-24 dB"},\n'
            "};",
            header,
        )

    def test_header_has_no_empty_arrays(self):
        # 使わない種類が残ると、MSVC で通らない空の配列になる
        self.assertNotIn("[] = {\n};", gen_layout.make_header(layout()))

    def test_header_has_the_hint(self):
        header = gen_layout.make_header(layout())
        self.assertIn("struct Hint {\n    double x;\n    double y;\n    double size;\n    const char* text;\n};", header)
        self.assertIn(
            'inline constexpr Hint kHint[] = {\n    {300, 266, 11, "Drag / Wheel: adjust     Shift: fine     '
            'Double-click: reset     Right-click: type a value"},\n};',
            header,
        )

    def test_header_has_the_entry_over_each_knob_value(self):
        # mock.html の entryRect と同じ場所。つまみの 2 つだけ
        header = gen_layout.make_header(layout())
        self.assertIn("inline constexpr double kEntryTextSize = 12;", header)
        self.assertIn(
            "inline constexpr EntryRect kEntryRect[] = {\n"
            "    {100, 78, 215, 76, 18},\n"
            "    {101, 262, 215, 76, 18},\n"
            "};",
            header,
        )

    def test_entry_and_hint_mistakes_are_errors(self):
        hint = next(n for n, i in enumerate(layout()["items"]) if i["type"] == "hint")
        for change in (
            lambda d: d.pop("entry"),
            lambda d: d.update(entry=76),
            lambda d: d["entry"].pop("size"),
            lambda d: d["entry"].update(x=1),
            lambda d: d["entry"].update(w="76"),
            lambda d: d["items"][hint].pop("text"),
            lambda d: d["items"][hint].update(size="11"),
            lambda d: d["items"][hint].update(param=1),
        ):
            data = layout()
            change(data)
            with self.assertRaises(gen_layout.LayoutError):
                gen_layout.check(data)

    def test_uidesc_has_one_view_per_control(self):
        uidesc = gen_layout.make_uidesc(layout())
        view = views(uidesc)
        self.assertEqual(numbers(view["attributes"]["size"]), [600, 276])
        got = {name: (c["attributes"]["custom-view-name"], c["attributes"].get("control-tag"))
               for name, c in view["children"].items()}
        self.assertEqual(got, {
            "background": ("background", None),
            "knob.100": ("knob", "param.100"),
            "knob.101": ("knob", "param.101"),
            "push.102.0": ("push.0", "param.102"),
            "push.102.1": ("push.1", "param.102"),
            "push.102.2": ("push.2", "param.102"),
        })
        tags = json.loads(uidesc)["vstgui-ui-description"]["control-tags"]
        self.assertEqual(tags, {"param.100": "100", "param.101": "101", "param.102": "102"})

    def test_view_areas_contain_the_control_and_do_not_overlap(self):
        controls = items("knob") + items("push")
        areas = []
        for i in controls:
            x, y, w, h = gen_layout.view_area(i)
            self.assertTrue(x <= i["x"] and y <= i["y"], i)
            self.assertTrue(x + w >= i["x"] + i["w"] and y + h >= i["y"] + i["h"], i)
            areas.append((x, y, x + w, y + h))
        for n, p in enumerate(areas):
            for q in areas[n + 1:]:
                self.assertFalse(p[0] < q[2] and q[0] < p[2] and p[1] < q[3] and q[1] < p[3], (p, q))

    def test_push_area_reaches_the_label(self):
        # 名前はランプの右、x + w + 34 から始まり、太字で約 40 px。枠の中に収める
        panel = next(i for i in items("panel") if i["label"] == "SLOPE")
        for i in items("push"):
            x, _, w, _ = gen_layout.view_area(i)
            self.assertGreaterEqual(x + w, i["x"] + i["w"] + 34 + 44)
            self.assertLess(x + w, panel["x"] + panel["w"])

    def test_mistakes_are_errors(self):
        def broken(change):
            data = layout()
            change(data)
            return data

        knob, push = (next(n for n, i in enumerate(layout()["items"]) if i["type"] == t) for t in ("knob", "push"))
        for change in (
            lambda d: d["items"][knob].pop("label"),
            lambda d: d["items"][knob].update(lable="x"),
            lambda d: d["items"][knob].update(type="dial"),
            lambda d: d["items"][knob].update(x="44"),
            lambda d: d["items"][knob].update(value=0),
            lambda d: d["items"].append(dict(d["items"][knob])),
            lambda d: d["items"][push].pop("value"),
            lambda d: d["items"][push].update(value=.5),
            lambda d: d["items"][push].update(value="0"),
            lambda d: d["items"][push].update(value=1),  # 同じ (param, value) が 2 つになる
            lambda d: d["colors"].update(body="red"),
            lambda d: d.pop("width"),
        ):
            with self.assertRaises(gen_layout.LayoutError):
                gen_layout.check(broken(change))
        with self.assertRaises(gen_layout.LayoutError):
            gen_layout.read_layout("<html></html>")

    def test_slide_and_menu_are_unknown(self):
        # Beeper にあって、ここでは使わない種類
        box = {"param": 200, "x": 0, "y": 0, "w": 10, "h": 10}
        for item in ({"type": "slide", **box}, {"type": "menu", "label": "a", "labelY": 1, **box}):
            data = layout()
            data["items"].append(item)
            with self.assertRaisesRegex(gen_layout.LayoutError, "知らない種類"):
                gen_layout.check(data)

    def test_strings_are_escaped(self):
        self.assertEqual(gen_layout.literal('a"b\\\u00b1'), '"a\\"b\\\\\u00b1"')


if __name__ == "__main__":
    unittest.main()
