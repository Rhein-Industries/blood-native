#!/usr/bin/env python3
"""Writes examples/gallery/main.blood from the pages next to it.

A page `examples/gallery/date_picker.blood` declares `DatePickerPage` (a struct whose fields all have
defaults), the enum `DatePickerMsg`, `draw_date_picker(s, mut v)` and `on_date_picker(mut s, move msg, mut cx)`.
Its first line, `/// Dates: Date picker`, has the group it is listed in, one of GROUPS, and its title.

A page may use services: `on_date_picker(..) needs { shell.Programs }`. Those of the package `shell` are provided by
its layer `shell.Live`; `std.sys.Env` is there anyway. What a page has to hear while another one shows, such as a
post, it looks for in `hear_date_picker(mut v)`.

    scripts/gallery.py           writes it
    scripts/gallery.py --check   only says whether it is what the pages say
"""
import pathlib, re, sys
here = pathlib.Path(__file__).resolve().parent.parent / "examples/gallery"
pages, hears, services = [], [], set()
GROUPS = ["Views", "Basics", "Choosing", "Typing", "Dates", "Layout", "Navigation", "Overlays", "Data", "Charts", "Documents", "Desktop"]

def needs(source, name):
    """The services that the page's function `name` needs, or None without such a function."""
    m = re.search(rf"\bfn {name}\(.*?\)(?: -> [^{{\n]*?)?(?: needs \{{([^}}]*)\}})? \{{", source)
    return m and {x.strip() for x in (m[1] or "").split(",") if x.strip()}

def clause(names): return f"needs {{ {', '.join(sorted(names))} }} " if names else ""

for f in sorted(here.glob("*.blood")):
    if f.stem in ("package", "main", "parts") or f.stem.endswith("_tests"): continue
    source = f.read_text()
    group, _, title = source.split("\n", 1)[0].removeprefix("///").strip().rpartition(": ")
    if group not in GROUPS: raise SystemExit(f"{f.name}: the first line has no group, one of {', '.join(GROUPS)}")
    services |= needs(source, f"on_{f.stem}") or set()
    if needs(source, f"hear_{f.stem}") is not None: hears.append(f.stem)
    pages.append((f.stem, "".join(w.capitalize() for w in f.stem.split("_")), title, group))
fields = "\n".join(f"    pub {k}: {n}Page = {n}Page {{}}" for k, n, *_ in pages)
msgs = "\n".join(f"    {n}({n}Msg)" for _, n, *_ in pages)
listed = sorted(pages, key=lambda p: (GROUPS.index(p[3]), p[2].lower()))
names = ",\n".join(f'    PageName {{ id: "{k}", title: "{t}", group: "{g}" }}' for k, _, t, g in listed)
draws = "\n".join(f'        "{k}" => draw_{k}(s.{k}, mut v)' for k, *_ in pages)
heard = "".join(f"    hear_{k}(mut v)\n" for k in hears)
layers = ["desktop.Host", "desktop.Bell", "system.Backend", "std.sys.Host"] + sorted({x.rsplit(".", 1)[0] + ".Live" for x in services if not x.startswith("std.")})
call = "{ mut s, move m, mut cx => on(mut s, move m, mut cx) }" if services else "on"
ons = "\n".join(f"        .{n}(m) => on_{k}(mut s.{k}, move m, mut cx)" for k, n, *_ in pages)
main = f'''// Written by scripts/gallery.py from the pages. Do not edit by hand.
/// Every component, one page each. `gallery select` opens at that page.
namespace gallery

pub struct State {{
    pub page: str = "{listed[0][0]}"
    pub shell: Shell = Shell {{}}
{fields}
}}

pub enum Msg {{
    Page(str)
    Shell(ShellMsg)
{msgs}
}}

const PAGES: [PageName; {len(pages)}] = [
{names},
]

pub fn draw(s: State, mut v: native.View<Msg>) {{
{heard}    frame(mut v, PAGES, s.page, s.shell) {{ mut v => page(s, mut v) }}
}}

priv fn page(s: State, mut v: native.View<Msg>) {{
    match s.page {{
{draws}
        _ => v.text("none", "There is no page called ${{s.page}}.")
    }}
}}

pub fn on(mut s: State, move msg: Msg, mut cx: native.Cx<Msg>) {clause(services)}{{
    match move msg {{
        .Page(name) => {{ s.page = move name; s.shell.listed = false }}
        .Shell(m) => on_shell(mut s.shell, move m, mut cx)
{ons}
    }}
}}

pub fn main() -> u8 {{
    let s = State {{}}
    let name = provide {{ std.sys.Host }} {{ std.os.args().get(0) ?? "" }}
    if !name.is_empty() {{ s.page = move name }}
    let app = system.App {{ id: "org.blood.Gallery", name: "Gallery", height: 680.0, single: false, keeps_window: false }}
    provide {{ {", ".join(layers)} }} {{ system.run<State, Msg>(app, move s, draw, {call}) }}
}}
'''
if "--check" in sys.argv:
    if (here / "main.blood").read_text() != main: raise SystemExit("examples/gallery/main.blood is not what the pages say: run scripts/gallery.py")
else: (here / "main.blood").write_text(main)
print(len(pages), "pages")
