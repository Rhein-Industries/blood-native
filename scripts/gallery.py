#!/usr/bin/env python3
"""Writes examples/gallery/main.blood from the pages next to it.

A page `examples/gallery/date_picker.blood` declares `DatePickerPage` (a struct whose fields all have
defaults), the enum `DatePickerMsg`, `draw_date_picker(s, mut v)` and `on_date_picker(mut s, move msg, mut cx)`.
Its first line, `/// Date picker`, is its title.

A page may use services: `on_date_picker(..) needs { shell.Programs }`. Those of the package `shell` are provided by
its layer `shell.Live`; `std.sys.Env` is there anyway. If something happens to a page from outside the window,
`news_date_picker() -> Vec<DatePickerMsg>` answers what did, whenever it is asked.
"""
import pathlib, re
here = pathlib.Path(__file__).resolve().parent.parent / "examples/gallery"
pages, news, services, hearing = [], [], set(), set()

def needs(source, name):
    """The services that the page's function `name` needs, or None without such a function."""
    m = re.search(rf"\bfn {name}\(.*?\)(?: -> [^{{\n]*?)?(?: needs \{{([^}}]*)\}})? \{{", source)
    return m and {x.strip() for x in (m[1] or "").split(",") if x.strip()}

def clause(names): return f"needs {{ {', '.join(sorted(names))} }} " if names else ""

for f in sorted(here.glob("*.blood")):
    if f.stem in ("package", "main", "parts") or f.stem.endswith("_tests"): continue
    source = f.read_text()
    title = source.split("\n", 1)[0].removeprefix("///").strip()
    services |= needs(source, f"on_{f.stem}") or set()
    more = needs(source, f"news_{f.stem}")
    if more is not None:
        news.append(f.stem)
        hearing |= more
    pages.append((f.stem, "".join(w.capitalize() for w in f.stem.split("_")), title))
fields = "\n".join(f"    pub {k}: {n}Page = {n}Page {{}}" for k, n, _ in pages)
msgs = "\n".join(f"    {n}({n}Msg)" for _, n, _ in pages)
names = ",\n".join(f'    ("{k}", "{t}")' for k, _, t in pages)
draws = "\n".join(f'        "{k}" => draw_{k}(s.{k}, mut v)' for k, _, _ in pages)
heard = "\n".join(f"    for m in move news_{k}() {{ out.push(.{n}(move m)) }}" for k, n, _ in pages if k in news)
layers = sorted({x.rsplit(".", 1)[0] + ".Live" for x in services | hearing if not x.startswith("std.")})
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

pub fn on(mut s: State, move msg: Msg, mut cx: native.Cx<Msg>) {clause(services)}{{
    match move msg {{
        .Page(name) => s.page = move name
{ons}
    }}
}}

/// What happened outside of the window since the last call.
priv fn news() -> Vec<Msg> {clause(hearing)}{{
    let out: Vec<Msg> = []
{heard}
    out
}}

pub fn main() -> u8 needs {{ std.sys.Env }} {{
    let s = State {{}}
    let name = std.os.args().get(0) ?? ""
    if !name.is_empty() {{ s.page = move name }}
    provide {{ {", ".join(["desktop.Host"] + layers)} }} {{
        desktop.run_with<State, Msg>("Gallery", 960.0, 680.0, move s, draw, {{ mut s, move m, mut cx => on(mut s, move m, mut cx) }}) {{ => news() }}
    }}
}}
''')
print(len(pages), "pages")
