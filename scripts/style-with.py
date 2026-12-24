#!/usr/bin/env python3
"""Writes packages/style/with.blood from the fields of the style structs. Run it after adding one."""
import pathlib, re
root = pathlib.Path(__file__).resolve().parent.parent

def fields(file, name):
    body = re.search(r"pub struct " + name + r" \{\n(.*?)\n\}", (root / file).read_text(), re.S).group(1)
    return re.findall(r"^    pub (\w+): (.+?) = (.+)$", body, re.M)

def lines(at, fs):
    out = []
    for name, kind, default in fs:
        own = f"m.{at}{name}"
        if kind.startswith("Vec<"): test = f"!{own}.is_empty()"
        elif kind.startswith("Option<"): test = f"{own}.is_some()"
        elif kind == "str": test = f"!{own}.is_empty()"
        elif kind == "bool": test = own if default == "false" else f"!{own}"
        else: test = f"{own} != d.{at}{name}"
        value = f"std.mem.take(mut {own})" if kind.startswith("Vec<") else f"std.mem.replace(mut {own}, .None)" if "Box<" in kind else own
        out.append(f"    if {test} {{ s.{at}{name} = {value} }}")
    return out

out = ["// Written by scripts/style-with.py from the fields of the structs. Do not edit by hand.",
       "namespace style", "",
       "/// `s` with everything that `more` sets. What `more` leaves at its default stays as it is in `s`,",
       "/// so this cannot set something back to its default.",
       "pub fn Style.with(move s: Style, move more: Style) -> Style {", "    let m = move more", "    let d = Style {}"]
out += lines("box.", fields("packages/layout/style.blood", "Style"))
out += lines("look.", fields("packages/style/style.blood", "Look"))
out += lines("text.", fields("packages/style/style.blood", "TextStyle"))
out += ["    if m.reading != .Auto { s.reading = m.reading }", "    if m.lines != 0 { s.lines = m.lines }", "    if m.nowrap { s.nowrap = true }", "    if m.selectable { s.selectable = true }", "    move s", "}", "",
  'test "a style adds to another without undoing it" {',
  "    let s = new().w(10.0).pad(4.0).bg(rgb(0x112233)).with(new().w(20.0).rounded(3.0))",
  "    assert s.box.width == .Px(20.0)", "    assert s.box.padding == edges(4.0)", "    assert s.look.bg == rgb(0x112233)", "    assert s.look.radius.tl == 3.0", "}"]
(root / "packages/style/with.blood").write_text("\n".join(out) + "\n")
