#!/usr/bin/env python3
"""Writes packages/style/with.blood from the fields of the style structs. Run it after adding one."""
import pathlib, re
root = pathlib.Path(__file__).resolve().parent.parent

def fields(file, name):
    body = re.search(r"pub struct " + name + r" \{\n(.*?)\n\}", (root / file).read_text(), re.S).group(1)
    return re.findall(r"^    pub (\w+): (.+?) = (.+)$", body, re.M)

def camel(s): return "".join(w.capitalize() for w in s.split("_"))

# Fields that count one by one, as an app says them one by one: the type, its parts, and how a part is called.
SIDES = [("top", "Top"), ("right", "Right"), ("bottom", "Bottom"), ("left", "Left")]
PARTS = {
    "Edges": SIDES,
    "Corners": [("tl", "Tl"), ("tr", "Tr"), ("br", "Br"), ("bl", "Bl")],
    "Cell": [("col", "Col"), ("col_end", "ColEnd"), ("row", "Row"), ("row_end", "RowEnd")],
    "Outline": [("width", "Width"), ("offset", "Offset"), ("color", "Color"), ("style", "Style")],
    "Transform": [(x, camel(x)) for x in ("x", "y", "share_x", "share_y", "scale_x", "scale_y", "rotate", "skew_x", "skew_y",
                                          "origin_x", "origin_y", "origin_dx", "origin_dy")],
}
NAMES = {"border_top": "BorderTopColor", "border_right": "BorderRightColor", "border_bottom": "BorderBottomColor",
         "border_left": "BorderLeftColor", "col": "CellCol"}

class Prop:
    """One property: its name in `Prop`, the path to it, its type and its default."""
    def __init__(s, name, path, kind, default): s.name, s.path, s.kind, s.default = name, path, kind, default
    @property
    def at(s): return "AT_" + re.sub(r"(?<=.)(?=[A-Z])", "_", s.name).upper()
    def differs(s, own, plain):
        x = f"{own}.{s.path}"
        if s.kind.startswith("Vec<"): return f"!{x}.is_empty()"
        if s.kind.startswith("Option<"): return f"{x}.is_some()"
        if s.kind == "str": return f"!{x}.is_empty()"
        if s.kind == "bool": return x if s.default == "false" else f"!{x}"
        return f"{x} != {plain}.{s.path}"
    def copied(s, own):
        """Reads the property for good. What is on the heap is cloned, as `own` may be needed again."""
        x = f"{own}.{s.path}"
        owned = s.kind == "str" or any(t in s.kind for t in ("Vec<", "Clip>", "Gradient>", "Repeat>"))
        return f"{x}.clone()" if owned else x

def props(file, struct, prefix="", skip=(), rename={}):
    out = []
    for name, kind, default in fields(file, struct):
        if name in skip: continue
        short = kind.split(".")[-1]
        if short in PARTS:
            for part, called in PARTS[short]: out.append(Prop(prefix + camel(name) + called, f"{name}.{part}", "part", ""))
        else: out.append(Prop(prefix + rename.get(name, camel(name)), name, kind, default))
    return out

box = props("packages/layout/style.blood", "Style", skip=("grid",), rename={"clip": "OverflowClip"})
grid = props("packages/layout/style.blood", "Grid", prefix="Grid")
look = props("packages/style/style.blood", "Look", skip=("effects",), rename=NAMES)
rest = props("packages/style/style.blood", "Style", skip=("box", "look", "text", "mirror", "said"))
effects = props("packages/style/effects.blood", "Effects", skip=("depth",))
text = props("packages/style/style.blood", "TextStyle", prefix="Text", skip=("letters", "said"))
letters = props("packages/style/letters.blood", "Letters", prefix="Letter")
style = box + grid + look + rest + effects
said = text + letters
assert len({p.name for p in style + said}) == len(style + said), "two properties of one name"
assert len(style) <= 192 and len(said) <= 64, f"no room: {len(style)}, {len(said)}"
place = {p.name: i for i, p in enumerate(style)} | {p.name: i for i, p in enumerate(said)}

def any_of(m, ps):
    """Whether one of the properties `ps` was said in the style `m`."""
    masks = {}
    for p in ps: masks[place[p.name] // 64] = masks.get(place[p.name] // 64, 0) | 1 << place[p.name] % 64
    return " || ".join(f"{m}.said.bits[{w}] & {mask:#x} != 0" for w, mask in masks.items())

out = ["// Written by scripts/style-with.py from the fields of the structs. Do not edit by hand.",
       "/// What a style says, property by property: adding one to another, and putting back defaults.",
       "namespace style", "",
       "/// The properties of a style, for `Style.reset`. Sides and corners are those where lines start on the left.",
       "@derive(Copy, Eq, Show) pub enum Prop {"]
line = "   "
for p in style + said:
    if len(line) + len(p.name) + 2 > 120: out.append(line); line = "   "
    line += f" {p.name},"
out += [line, "}", ""]
out += ["/// All of them, for tests.", f"priv const ALL_PROPS: [Prop; {len(style + said)}] = ["]
line = "   "
for p in style + said:
    if len(line) + len(p.name) + 3 > 120: out.append(line); line = "   "
    line += f" .{p.name},"
out += [line, "]", ""]
out += [f"priv const {p.at}: u32 = {place[p.name]}" for p in style + said] + [""]

def merged(ps, own, more, plain, says, pad="    "):
    return [f"{pad}if {says}({p.at}) || {p.differs(more, plain)} {{ {own}.{p.path} = {p.copied(more)} }}" for p in ps]

out += ["/// `s` with everything that `more` says, side by side and corner by corner.",
        "pub fn Style.with(move s: Style, move more: Style) -> Style {", "    let m = move more", "    let d = Style {}",
        "    if s.mirror.is_some() || m.mirror.is_some() { s.mirror = .Some(Box.new(s.mirrored().with(m.mirrored()))) }"]
out += merged([Prop(p.name, "box." + p.path, p.kind, p.default) for p in box], "s", "m", "d", "m.said.has")
out += [f"    if m.box.grid.is_some() || {any_of('m', grid)} {{", "        let own = grid_of(s.box)", "        let new = grid_of(m.box)"]
out += merged(grid, "own", "new", "none", "m.said.has", "        ")
out += ["        s.box.grid = .Some(Box.new(move own))", "    }"]
out += merged([Prop(p.name, "look." + p.path, p.kind, p.default) for p in look], "s", "m", "d", "m.said.has")
out += [f"    if m.look.effects.is_some() || {any_of('m', effects)} {{", "        let own = s.look.effects_of()",
        "        let new = m.look.effects_of()", "        let none = Effects {}"]
out += merged(effects, "own", "new", "none", "m.said.has", "        ")
out += ["        s.look.effects = if own == none { .None } else { .Some(Box.new(move own)) }", "    }"]
out += merged(rest, "s", "m", "d", "m.said.has")
out += ["    s.text = (std.mem.replace(mut s.text, TextStyle {})).with(m.text)", "    s.said.add(m.said)", "    move s", "}", ""]

# Texts.
mask = sum(1 << place[p.name] for p in letters)
apart = {"bg", "raise"}
def over(ps, own, more, plain):
    out = []
    for p in ps:
        test = f"t.says({p.at}) || {p.differs(more, plain)}"
        if p.path in apart: test = f"!all || {test}"
        out.append(f"if {test} {{ {own}.{p.path} = {p.copied(more)} }}")
    return out
out += ["/// `t` where it says something, and `around` where it does not. Without `all`, what texts do not take over from",
        "/// around them comes from `t` in any case.",
        "priv fn over(t: TextStyle, around: TextStyle, all: bool) -> TextStyle {", "    let out = around.clone()", "    let d = TextStyle {}"]
out += ["    " + x for x in over(text, "out", "t", "d")]
out += [f"    if t.letters.is_some() || t.said & {mask:#x} != 0 || (!all && out.letters.is_some()) {{", "        let own = out.letters_of()",
        "        let new = t.letters_of()", "        let none = Letters {}"]
out += ["        " + x for x in over(letters, "own", "new", "none")]
out += ["        out.letters = if own == none { .None } else { .Some(Box.new(move own)) }", "    }", "    out.said |= t.said", "    out", "}", ""]

out += ["/// Puts properties back to what a box has if nothing is said, also where this style is added to another that says",
        "/// something else: `base.with(style.new().reset([.Shadows, .MarginTop]))`.",
        "pub fn Style.reset(move s: Style, props: [Prop]) -> Style {", "    let d = Style {}", "    for p in props {",
        "        let at = place_of(p)", "        if at >= TEXT_FROM {", "            s.text = (std.mem.replace(mut s.text, TextStyle {})).reset([p])",
        "            continue", "        }", "        s.said.say(at)", "        match p {"]
for p in box: out.append(f"            .{p.name} => {{ s.box.{p.path} = d.box.{p.path} }}")
for p in grid: out.append(f"            .{p.name} => on_grid(mut s.box) {{ g => g.{p.path} = {p.default} }}")
for p in look:
    v = "[]" if p.kind.startswith("Vec<") else f"d.look.{p.path}"
    out.append(f"            .{p.name} => {{ s.look.{p.path} = {v} }}")
for p in rest: out.append(f"            .{p.name} => {{ s.{p.path} = d.{p.path} }}")
for p in effects: out.append(f"            .{p.name} => s.look.effect {{ e => e.{p.path} = {p.default} }}")
out += ["            _ => {}", "        }", "        s.reset_mirror(at)", "    }", "    move s", "}", ""]
out += ["/// `Style.reset` for a part of a text: `reset([.TextItalic])` makes one upright inside of an italic text.",
        "pub fn TextStyle.reset(move t: TextStyle, props: [Prop]) -> TextStyle {", "    for p in props {", "        let at = place_of(p)",
        "        if at < TEXT_FROM { continue }", "        t.say(at - TEXT_FROM)", "        match p {"]
for p in text: out.append(f"            .{p.name} => {{ t.{p.path} = {p.default} }}")
for p in letters: out.append(f"            .{p.name} => t.letter {{ l => l.{p.path} = {p.default} }}")
out += ["            _ => {}", "        }", "    }", "    move t", "}", ""]
out += ["/// The properties of texts are counted from here.", "priv const TEXT_FROM: u32 = 1000", "",
        "priv fn place_of(p: Prop) -> u32 {", "    match p {"]
out += [f"        .{p.name} => {p.at}" for p in style] + [f"        .{p.name} => TEXT_FROM + {p.at}" for p in said] + ["    }", "}"]
(root / "packages/style/with.blood").write_text("\n".join(out) + "\n")
