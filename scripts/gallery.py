#!/usr/bin/env python3
"""Writes examples/gallery/main.blood from the pages next to it.

A page `examples/gallery/date_picker.blood` declares `DatePickerPage` (a struct whose fields all have
defaults), the enum `DatePickerMsg`, `draw_date_picker(s, mut v)` and `on_date_picker(mut s, move msg, mut cx)`.
Its first line, `/// Date picker`, is its title.
"""
import pathlib, re
here = pathlib.Path(__file__).resolve().parent.parent / "examples/gallery"
pages = []
for f in sorted(here.glob("*.blood")):
    if f.stem in ("package", "main", "parts") or f.stem.endswith("_tests"): continue
    title = f.read_text().split("\n", 1)[0].removeprefix("///").strip()
    pages.append((f.stem, "".join(w.capitalize() for w in f.stem.split("_")), title))
fields = "\n".join(f"    pub {k}: {n}Page = {n}Page {{}}" for k, n, _ in pages)
msgs = "\n".join(f"    {n}({n}Msg)" for _, n, _ in pages)
names = ",\n".join(f'    ("{k}", "{t}")' for k, _, t in pages)
draws = "\n".join(f'        "{k}" => draw_{k}(s.{k}, mut v)' for k, _, _ in pages)
ons = "\n".join(f"        .{n}(m) => on_{k}(mut s.{k}, move m, mut cx)" for k, n, _ in pages)
(here / "main.blood").write_text(f'''// Written by scripts/gallery.py from the pages. Do not edit by hand.
/// Every component, one page each. `gallery select` opens at that page.
namespace gallery

pub struct State {{
    pub page: str = "{pages[0][0]}"
{fields}
}}

pub enum Msg {{
    Page(str)
{msgs}
}}

const PAGES: [(str, str); {len(pages)}] = [
{names},
]

pub fn draw(s: State, mut v: native.View<Msg>) {{
    frame(mut v, PAGES, s.page) {{ mut v => page(s, mut v) }}
}}

priv fn page(s: State, mut v: native.View<Msg>) {{
    match s.page {{
{draws}
        _ => v.text("none", "There is no page called ${{s.page}}.")
    }}
}}

pub fn on(mut s: State, move msg: Msg, mut cx: native.Cx<Msg>) {{
    match move msg {{
        .Page(name) => s.page = move name
{ons}
    }}
}}

pub fn main() -> u8 {{
    let s = State {{}}
    let name = provide {{ std.sys.Host }} {{ std.os.args().get(0) ?? "" }}
    if !name.is_empty() {{ s.page = move name }}
    let app = system.App {{ id: "org.blood.Gallery", name: "Gallery", height: 680.0, single: false, keeps_window: false }}
    provide {{ desktop.Host, desktop.Bell, system.Backend, std.sys.Host }} {{ system.run<State, Msg>(app, move s, draw, on) }}
}}
''')
print(len(pages), "pages")
