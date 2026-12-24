#!/usr/bin/env python3
"""Turns Taffy's layout fixtures (MIT) into test data for this package.

    python3 -I convert.py <taffy>/tests/xml <this folder>

Taffy keeps one XML file per test: a tree of boxes with CSS properties, and where a browser put
them. Each comes in four variants, of `box-sizing` and `direction`. This writes one Blood file per
group of tests, with one line per test:

    name|variants|room|boxes|frames|frames...

`variants` has a digit for each variant that holds: 0 is border-box and left to right, 1 is
content-box, 2 is right to left, 3 is both. `room` is the root's width and height, `x` for none,
and `u` behind it if the frames are not rounded. A box is its depth and its properties; a frame is
`x,y,w,h` and maybe how far the box scrolls. There are frames for each variant, `=` if they are
those of the one before. What the package has no word for is left out and counted.
"""
import os
import re
import sys
import xml.etree.ElementTree as ET
from collections import Counter

GROUPS = ["flex", "block", "blockflex", "leaf", "grid", "blockgrid", "gridflex"]
VARIANTS = ["border_box_ltr", "content_box_ltr", "border_box_rtl", "content_box_rtl"]
SIDES = ["top", "right", "bottom", "left"]
FITS = {"min-content": "min", "max-content": "max", "fit-content": "fit", "stretch": "all", "content": "content"}
PLAIN = {
    "width": "w", "height": "h", "min-width": "minw", "min-height": "minh", "max-width": "maxw", "max-height": "maxh",
    "flex-basis": "basis", "flex-grow": "grow", "flex-shrink": "shrink", "aspect-ratio": "ratio", "column-gap": "gc",
    "row-gap": "gr", "scrollbar-width": "bar",
}


class Inexpressible(Exception):
    pass


def number(text):
    return ("%.5f" % float(text)).rstrip("0").rstrip(".")


def length(value, prop):
    if value == "auto":
        return "a"
    if value.endswith("px"):
        return number(value[:-2])
    if re.fullmatch(r"-?[0-9.]+%", value):
        return number(value[:-1]) + "%"
    if value in FITS and prop in ("width", "height", "flex-basis"):
        return FITS[value]
    if re.fullmatch(r"[0-9.]+", value):
        return number(value)
    raise Inexpressible(prop + ": " + re.sub(r"[0-9.]+", "N", value))


def sides(box, key, prefix, default):
    values = [length(box.get(prefix + side, default), key) for side in SIDES]
    if all(v == length(default, key) for v in values):
        return []
    return [key + "=" + (values[0] if len(set(values)) == 1 else ",".join(values))]


def turned(word, turn):
    """`start` and `end` as `flex-start` and `flex-end`, which `turn` around with the container."""
    return {"start": "end", "end": "start"}[word] if turn else word


def align(value, turn, box, parent, inline):
    if value.startswith("unsafe "):
        value = value[7:]
    if value.startswith("safe "):
        raise Inexpressible("safe alignment")
    if value in ("self-start", "self-end"):
        other = inline and box.get("direction", "ltr") != parent.get("direction", "ltr")
        value = turned(value[5:], other)
    if value in ("start", "end"):
        return turned(value, turn)
    if value in ("flex-start", "flex-end"):
        return value[5:]
    if value in ("center", "baseline", "stretch", "space-between", "space-around", "space-evenly"):
        return value
    raise Inexpressible("alignment " + value)


def split(text, at):
    """`text` split where `at` matches outside of brackets."""
    parts, depth, start = [], 0, 0
    for i, c in enumerate(text):
        depth += (c in "([") - (c in ")]")
        if depth == 0 and c == at:
            parts.append(text[start:i])
            start = i + 1
    return [p.strip() for p in parts + [text[start:]] if p.strip()]


def bound(value):
    if value in ("min-content", "max-content"):
        return FITS[value]
    if re.fullmatch(r"[0-9.]+fr", value):
        return number(value[:-2]) + "f"
    return length(value, "track")


def track(value):
    if value.startswith("minmax("):
        return "/".join(bound(v) for v in split(value[7:-1], ","))
    if value.startswith("fit-content("):
        return "fit:" + length(value[12:-1], "track")
    return bound(value)


def tracks(box, prop, key):
    """The tracks of a list, those that are repeated until the grid is full apart from the others,
    and the names of the lines between them, as `name@place`."""
    text = box.get(prop, "none")
    if text == "none":
        return []
    if "subgrid" in text or "calc" in text:
        raise Inexpressible(prop + ": " + text)
    out, more, names, more_names = [], [], [], []

    def listed(values, into, into_names, before):
        for value in values:
            if value.startswith("["):
                into_names += ["%s@%d" % (name, len(into) + before) for name in value[1:-1].split()]
            else:
                into.append(track(value))

    for value in split(text, " "):
        if not value.startswith("repeat("):
            listed([value], out, names, len(more))
            continue
        count, rest = value[7:-1].split(",", 1)
        if count in ("auto-fill", "auto-fit"):
            if more:
                raise Inexpressible("two lists of repeated tracks")
            found = []
            listed(split(rest, " "), found, more_names, 0)
            more = ["r%s=%d:%d:%s" % (key, len(out), count == "auto-fit", ",".join(found))]
        else:
            for _ in range(int(count)):
                listed(split(rest, " "), out, names, len(more))
    lists = (("n", names), ("m", more_names))
    return [key + "=" + ",".join(out)] * (len(out) > 0) + more + [n + key + "=" + ",".join(v) for n, v in lists if v]


def line(value):
    if value == "auto":
        return "a"
    if re.fullmatch(r"span [0-9]+", value):
        return "s" + value[5:]
    if re.fullmatch(r"-?[0-9]+", value):
        return value
    words = value.split()
    numbers = [w for w in words if re.fullmatch(r"-?[0-9]+", w)]
    names = [w for w in words if w != "span" and w not in numbers]
    if len(names) != 1:
        raise Inexpressible("line " + value)
    if "span" in words:
        return "t:%s:%s" % (names[0], (numbers + ["1"])[0])
    return "n:%s:%s" % (names[0], (numbers + ["0"])[0])


def cells(box):
    """The tracks of a grid, and where a box is in one."""
    out = []
    if box.get("grid-template-areas", "none") != "none":
        raise Inexpressible("areas")
    for name, key in (("template-columns", "cols"), ("template-rows", "rows"), ("auto-columns", "acols"), ("auto-rows", "arows")):
        out += tracks(box, "grid-" + name, key)
    flow = box.get("grid-auto-flow", "row")
    if flow != "row":
        out.append("flow=" + flow.replace(" ", "-"))
    sides = [line(box.get("grid-" + side, "auto")) for side in ("column-start", "column-end", "row-start", "row-end")]
    return out + ["cell=" + ",".join(sides)] * (sides != ["a"] * 4)


def properties(box, parent, own):
    """The properties of `box`; `own` keeps its direction and box sizing among them."""
    out = []
    display = box.get("display", "flex")
    flex = display == "flex"
    if display != "flex":
        out.append("d=" + display)
    for name in ("float", "clear", "text-align", "flex-line-count", "contain", "is-table", "calc"):
        if box.get(name, "none") not in ("none", "auto"):
            raise Inexpressible(name)
    if box.get("writing-mode", "horizontal-tb") != "horizontal-tb":
        raise Inexpressible("writing-mode")
    position = box.get("position", "static")
    if position != "relative":
        out.append("p=" + position)
    for name, key in PLAIN.items():
        if name in box.attrib and box.get(name) != "auto":
            out.append(key + "=" + length(box.get(name), name))
    out += sides(box, "margin", "margin-", "0px") + sides(box, "padding", "padding-", "0px")
    out += sides(box, "border", "border-", "0px") + sides(box, "inset", "", "auto")
    out += cells(box)
    direction = box.get("flex-direction", "row")
    if direction != "row":
        out.append("dir=" + direction)
    wrap = box.get("flex-wrap", "nowrap")
    if "balance" in wrap:
        raise Inexpressible("flex-wrap: balance")
    if wrap != "nowrap":
        out.append("wrap=" + wrap)
    back, wrap_back = flex and "reverse" in direction, flex and "reverse" in wrap
    if box.get("justify-content", "normal") != "normal":
        out.append("jc=" + align(box.get("justify-content"), back, box, parent, False))
    if box.get("align-content", "normal") != "normal":
        value = align(box.get("align-content"), wrap_back, box, parent, False)
        if value == "stretch" and display not in ("flex", "grid"):
            raise Inexpressible("align-content: stretch on a block box")
        out.append("ac=" + value)
    if box.get("align-items", "normal") not in ("normal", "self-start", "self-end"):
        out.append("ai=" + align(box.get("align-items"), wrap_back, box, parent, False))
    if box.get("justify-items", "normal") not in ("normal", "self-start", "self-end"):
        out.append("ji=" + align(box.get("justify-items"), False, box, parent, False))
    in_flex = parent.get("display", "flex") == "flex"
    column = in_flex and "column" in parent.get("flex-direction", "row")
    # The package has no way to say `stretch` for all items of a grid, which is more than `normal`.
    in_grid = parent.get("display", "flex") == "grid"
    own_align = box.get("align-self", "auto")
    if own_align == "auto" and in_grid and parent.get("align-items") == "stretch":
        own_align = "stretch"
    if own_align == "auto" and parent.get("align-items", "normal").startswith("self-"):
        own_align = parent.get("align-items")
    if own_align != "auto":
        turn = in_flex and "reverse" in parent.get("flex-wrap", "nowrap")
        out.append("as=" + align(own_align, turn, box, parent, column))
    own_align = box.get("justify-self", "auto")
    if own_align == "auto" and in_grid and parent.get("justify-items", "normal").removeprefix("self-") in ("stretch", "start", "end"):
        own_align = parent.get("justify-items")
    if own_align != "auto":
        out.append("js=" + align(own_align, False, box, parent, True))
    for name, key in (("overflow-x", "ox"), ("overflow-y", "oy")):
        if box.get(name, "visible") != "visible":
            out.append(key + "=" + box.get(name))
    text = (box.text or "").strip()
    if len(box) == 0 and text:
        if re.sub("[HX\u200b]", "", text):
            raise Inexpressible("text " + text)
        out.append("text=" + ",".join(str(len(word)) for word in text.split("\u200b") if word))
    if own:
        out += ["rtl=1"] * (box.get("direction") == "rtl") + ["content=1"] * (box.get("box-sizing") == "content-box")
    return " ".join(out)


def boxes(box, parent, own, depth=0):
    rest = [boxes(kid, box, own, depth + 1) for kid in box]
    return ";".join([(str(depth) + " " + properties(box, parent, own)).strip()] + rest)


def frames(node, box, parent, holder):
    """The frames, relative to the parent. Taffy's are relative to the box that a box is placed
    against, which for absolute ones can be further out: `holder` is where that is."""
    x, y = float(node.get("x")), float(node.get("y"))
    if box.get("position", "static") == "absolute":
        x, y = x + holder[0], y + holder[1]
    values = [x, y, float(node.get("width")), float(node.get("height"))]
    if "scroll_width" in node.attrib and "scroll_height" in node.attrib:
        values += [float(node.get("scroll_width")), float(node.get("scroll_height"))]
    held = (0.0, 0.0) if box.get("position", "static") != "static" else (holder[0], holder[1])
    out = [",".join(number(v) for v in values)]
    for kid, kid_box in zip(node, box, strict=True):
        kid_holder = held if held == (0.0, 0.0) and box.get("position", "static") != "static" else (held[0] - x, held[1] - y)
        out += frames(kid, kid_box, box, kid_holder)
    return out


def same_but_variant(test):
    """Whether every box has the direction and box sizing that the variant's name says."""
    name, root = test
    rtl, content = name.endswith("rtl"), "content_box" in name.rsplit("__", 1)[1]
    return all((b.get("direction") == "rtl") == rtl and (b.get("box-sizing") == "content-box") == content for b in root.find("input")[0].iter())


def convert(folder, group, missing):
    tests = {}
    for file in sorted(os.listdir(os.path.join(folder, group))):
        root = ET.parse(os.path.join(folder, group, file)).getroot()
        name, variant = root.get("name").rsplit("__", 1)
        tests.setdefault(name, {})[VARIANTS.index(variant)] = root
    lines, count = [], 0
    for name, variants in tests.items():
        shared = {}
        for variant, root in sorted(variants.items()):
            view = root.find("viewport")
            room = ",".join("x" if v == "max-content" else number(v.removesuffix("px")) for v in (view.get("width"), view.get("height")))
            if root.get("use-rounding") != "true":
                room += ",u"
            box = root.find("input")[0]
            own = not same_but_variant((root.get("name"), root))
            try:
                key = (room, boxes(box, ET.Element("div"), own))
            except Inexpressible as reason:
                missing[group, str(reason)] += 1
                continue
            frame = ";".join(frames(root.find("expectations")[0], box, None, (0.0, 0.0)))
            shared.setdefault(key, []).append((variant, frame, own))
            count += 1
        for (room, box), found in shared.items():
            last, out = None, []
            for _, frame, _ in found:
                out.append("=" if frame == last else frame)
                last = frame
            digits = "".join("0" if own else str(variant) for variant, _, own in found)
            lines.append("|".join([name, digits, room, box] + out))
    return lines, count


def main():
    folder, target = sys.argv[1:]
    missing = Counter()
    for group in GROUPS:
        lines, count = convert(folder, group, missing)
        with open(os.path.join(target, group + "_tests.blood"), "w") as file:
            file.write("// Converted from the tests of Taffy (https://github.com/DioxusLabs/taffy, MIT) by convert.py.\n")
            file.write("namespace layout\n\n/// %d tests; `convert.py` says how to read them.\n" % count)
            file.write('priv const %s_FIXTURES: str = r"%s\n"\n' % (group.upper(), "\n".join(lines)))
        print("%s: %d tests in %d lines" % (group, count, len(lines)))
    for (group, reason), count in sorted(missing.items()):
        print("left out of %s: %d with %s" % (group, count, reason))


main()
