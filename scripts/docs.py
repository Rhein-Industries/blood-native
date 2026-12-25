#!/usr/bin/env python3
"""Keeps the documentation true: every sample in it compiles, every link in it leads somewhere.

    scripts/docs.py          writes docs/samples/ from the pages and the table of packages in the
                             repository map, then checks the links
    scripts/docs.py --check  changes nothing; fails if something is out of date or a link is dead
                             Both fail if a component of base/ lacks a page in docs/elements/, a line in the
                             index there, or a use in the gallery.
    scripts/docs.py --web    also asks the web about links to other sites
    scripts/docs.py --app    also makes the apps of docs/first-app.md and docs/project-structure.md from the last
                             commit, as a reader would, in folders outside, and tests and builds them

A block marked `blood` in README.md or docs/ is a sample. The samples of a page become one package in
docs/samples/, a member of the workspace, so `blood check` compiles them and `blood test` runs the tests
among them like any other code. Comments say under which heading of the page they stand.

A sample holds whole definitions. What a reader does not need to see goes into comments of the page:

    <!-- blood: in fn page(s: State, mut v: native.View<Msg>) -->
        The next sample is the body of this function.
    <!-- blood: with
    pub struct State { pub open: bool = false }
    -->
        Code that the samples after it need.
    <!-- blood: new slices -->
        What follows shares nothing with what came before. It gets this name in the package.
    <!-- blood: file app/main.blood -->
        The next sample is a whole file of the app that the page has the reader make: see --app.

    <!-- blood: needs Dep { name: "pty", source: .Blood, allow_ffi: true } -->
        A package that the script does not list by itself, or that needs more said. One line for each.

What the text says in code is checked as well: `cx.after(...)`, `base.select` and `native.WANTS_DROP` have to be public names,
`scripts/check.sh` a file, and the example of `blood run tasks.main` has to be there.

A sample that begins with `Package {` or `Workspace {` is a manifest: what it names has to exist, and the
dependencies have to cover the packages that the page uses. Code that does not compile, or is no Blood, is marked otherwise (`text`).
"""
import argparse, concurrent.futures, pathlib, re, shutil, subprocess, sys, tempfile, urllib.request

ROOT = pathlib.Path(__file__).resolve().parent.parent
SAMPLES = ROOT / "docs/samples"
REPO = "https://github.com/Rhein-Industries/blood-native"
FILES = {}  # the files that a page has its reader write, by page and name
problems = []


def problem(file, line, text):
    problems.append(f"{file.relative_to(ROOT)}:{line}: {text}")


def tracked():
    """Every file of the repository, new ones included, so that a build folder cannot satisfy a link."""
    out = subprocess.run(["git", "ls-files", "-z", "-co", "--exclude-standard"], cwd=ROOT, text=True, capture_output=True, check=True)
    return {p for p in out.stdout.split("\0") if p and (ROOT / p).exists()}


def packages(files):
    """The packages of the workspace by name, with their folders."""
    found = {}
    for f in files:
        if f.endswith("package.blood") and not f.startswith("docs/samples/"):
            name = re.search(r'\bname:\s*"([^"]+)"', (ROOT / f).read_text())
            if name: found[name.group(1)] = f.rpartition("/")[0]
    return found


# ---- samples ----

def parts_of(page):
    """The samples and the hidden code of a page: (what it is, its argument, first line, text)."""
    lines = page.read_text().split("\n")
    parts, wrap, name, i = [], None, None, 0
    while i < len(lines):
        line = lines[i]
        if m := re.match(r"<!-- blood: (\w+) ?(.*)$", line):
            kind, rest, start = m.group(1), m.group(2), i
            if rest.endswith("-->"):
                rest, text = rest[:-3].strip(), []
            else:
                text = []
                i += 1
                while i < len(lines) and lines[i] != "-->":
                    text.append(lines[i])
                    i += 1
                if i == len(lines): problem(page, start + 1, "this comment has no end")
            if kind == "in": wrap = " ".join([rest, *text]).strip()
            elif kind == "file": name = rest
            elif kind == "needs": parts.append(("needs", rest, start + 1, []))
            elif kind == "with": parts.append(("code", None, start + 2, text))
            elif kind == "new":
                if not re.fullmatch(r"[a-z]\w*", rest): problem(page, start + 1, "`blood: new` needs a name in small letters")
                parts.append(("new", rest, start + 1, []))
            else: problem(page, start + 1, f"no such instruction: {kind}")
        elif m := re.match(r"( *)(`{3,}|~{3,})\s*(\S*)", line):
            indent, fence, lang, start = len(m.group(1)), m.group(2), m.group(3), i
            text = []
            i += 1
            while i < len(lines) and not lines[i].strip().startswith(fence):
                text.append(lines[i][indent:] if lines[i][:indent].isspace() else lines[i])
                i += 1
            if i == len(lines): problem(page, start + 1, "this block has no end")
            if name: FILES.setdefault(page, {})[name] = "\n".join(text) + "\n"
            name = None
            if lang == "blood":
                manifest = re.match(r"(//.*\n|\s)*(Package|Workspace) \{", "\n".join(text))
                parts.append(("manifest" if manifest else "code", wrap, start + 2, text))
                wrap = None
            elif wrap:
                problem(page, start + 1, "`blood: in` has to stand before a sample")
            elif lang == "":
                problem(page, start + 1, "say what this block holds, `text` if nothing else fits")
            elif lang.lower() == "blood":
                problem(page, start + 1, f"write `blood` in small letters, or nobody compiles this `{lang}`")
        elif re.match(r"\s*((>|[-*+]|\d+[.)])\s*)+(`{3,}|~{3,})", line):
            problem(page, i + 1, "a block has to begin on a line of its own, or nobody compiles it")
        i += 1
    if wrap: problem(page, len(lines), "`blood: in` has no sample after it")
    return parts


def names_in(text, known):
    """The packages whose names stand before a dot in Blood code."""
    # Strings and comments in one go: an address in a string has `//` in it.
    text = re.sub(r'"(?:[^"\\]|\\.)*"|//.*', lambda m: " ".join(re.findall(r"\$\{([^}]*)\}", m.group(0))) if m.group(0)[0] == '"' else "", text)
    return {n for n in re.findall(r"(?<![\w.])([a-z_]\w*)\.", text) if n in known}


# What an app grants: `base` brings the terminal, whose packages have C code and read the environment.
GRANTS = {"app": ", caps: [.Clock, .Env, .Fs, .Process], allow_ffi: true", "base": ", caps: [.Env], allow_ffi: true", "desktop": ", allow_ffi: true", "net": ", allow_ffi: true"}


def sample_package(page, known):
    """The package made from the samples of a page: its name and its files, or None without samples."""
    parts = parts_of(page)
    if not any(p[0] in ("code", "manifest") for p in parts): return None
    at = page.relative_to(ROOT)
    # README.md at the top is `front`, as docs/README.md is `readme`.
    path = at.relative_to("docs") if at.parts[0] == "docs" else pathlib.Path("front")
    name = "docs_" + re.sub(r"\W", "_", "_".join(path.with_suffix("").parts).lower())
    package, out, manifests, needs = name, [], [], {}
    code = "\n".join("\n".join(t) for k, _, _, t in parts if k == "code")
    if own := re.search(r"^namespace (\w+)", code, re.M): package = own.group(1)
    where, written, main = package, None, None
    headings = [(n, m.group(1)) for n, l in prose_of(page) if (m := re.match(r"#+ +(.+?)\s*#*$", l))]
    for kind, wrap, line, text in parts:
        if kind == "new":
            where = f"{package}.{wrap}"
        elif kind == "needs":
            needs[re.search(r'name: "([^"]+)"', wrap).group(1)] = wrap
        elif kind == "manifest":
            manifests.append((line, "\n".join(text)))
        else:
            first = re.search(r"^namespace (\S+)", "\n".join(text), re.M)
            if not first and written != where: out.append(f"namespace {where}")
            written = first.group(1) if first else where
            if any(t.startswith("pub fn main(") for t in [wrap or "", *text]): main = written
            # Not the number of the line: then a new sentence at the top would change every sample below it.
            under = [title for n, title in headings if n < line]
            out.append(f"// {at}" + (f", {under[-1]}" if under else ""))
            if wrap: out += [f"{wrap} {{", *(f"    {t}" if t else "" for t in text), "}"]
            else: out += text
        if kind not in ("new", "needs"): out.append("")
    used = names_in("\n".join(out), known) - {package}
    for line, text in manifests:
        if "Workspace {" in text:
            # Whatever an app of the page needs has to be among the members.
            given = [m.removeprefix("blood-native/") for m in re.findall(r'"(blood-native/[^"]+)"', text)]
            # And what those that are members need, whether the app uses them or not: Blood asks for it.
            todo = sorted(used | {n for n, folder in known.items() if any(re.fullmatch(m.replace("*", "[^/]+"), folder) for m in given)})
            seen = set(todo)
            while todo:
                folder = known[todo.pop()]
                if not any(re.fullmatch(m.replace("*", "[^/]+"), folder) for m in given): problem(page, line, f"{folder} is needed, and no member")
                for d in re.findall(r'Dep \{ name: "([^"]+)"[^}]*\}', (ROOT / folder / "package.blood").read_text()):
                    if d in known and d not in seen:
                        seen.add(d)
                        todo.append(d)
            pin = re.compile(r'toolchain: "([^"]+)"')
            if (at_pin := pin.search(text)) and at_pin.group(1) != pin.search((ROOT / "workspace.blood").read_text()).group(1):
                problem(page, line, "the toolchain is not the one in workspace.blood")
            continue
        deps = {}
        for d in re.finditer(r'Dep \{ name: "([^"]+)"(.*)', text): deps[d.group(1)] = d.group(2)
        for dep, rest in deps.items():
            if ".Blood }" in rest: continue
            if dep not in known: problem(page, line, f"the repository has no package `{dep}`")
            elif GRANTS.get(dep, "") not in rest: problem(page, line, f"an app that uses `{dep}` has to write{GRANTS[dep].removeprefix(',')}")
            elif (path := re.search(r'path: "([^"]+)"', rest)) and path.group(1) != known[dep]:
                problem(page, line, f"`{dep}` is in {known[dep]}, not in {path.group(1)}")
        if code:
            for missing in sorted(used - deps.keys()): problem(page, line, f"the samples use `{missing}`, which this manifest lacks")
    if not out: return None
    for n in used: needs.setdefault(n, f'Dep {{ name: "{n}"{GRANTS.get(n, "")} }}')
    deps = ", ".join(needs[n] for n in sorted(needs))
    # What reaches for C itself has to say so.
    ffi = "    ffi: Ffi {}\n" if "std.os.Libc" in "\n".join(out) else ""
    entry = f'    entry: "{main}.main"\n' if main else ""
    note = f"// Written by scripts/docs.py from {at}. Change that page and run the script again.\n"
    manifest = f'{note}/// The samples of {at}, for the compiler.\nPackage {{\n    name: "{package}"\n{entry}    deps: [{deps}]\n{ffi}}}\n'
    return name.removeprefix("docs_"), {"package.blood": manifest, "samples.blood": note + "\n".join(out).rstrip() + "\n"}


def write_samples(pages, known, check):
    wanted = {}
    for page in pages:
        made = sample_package(page, known)
        if made: wanted |= {SAMPLES / made[0] / f: text for f, text in made[1].items()}
    there = {p: p.read_text() for p in SAMPLES.glob("*/*.blood")} if SAMPLES.exists() else {}
    if wanted == there: return len(wanted) // 2
    if check:
        for p in sorted(wanted.keys() | there.keys()):
            if wanted.get(p) != there.get(p): problem(p, 1, "out of date: run scripts/docs.py")
    else:
        shutil.rmtree(SAMPLES, ignore_errors=True)
        for p, text in wanted.items():
            p.parent.mkdir(parents=True, exist_ok=True)
            p.write_text(text)
    return len(wanted) // 2


# ---- the table of packages ----

def write_packages(known, check):
    """Fills the table of the repository map with the first sentence of each package."""
    page = ROOT / "docs/dev/repository-map.md"
    rows = ["| Package | What it is |", "|---|---|"]
    for name, folder in sorted(known.items()):
        # What is deeper belongs to a package, such as the apps that the tool makes.
        if not folder.startswith("packages/") or folder.count("/") > 1: continue
        about = " ".join(re.findall(r"^/// ?(.*)$", (ROOT / folder / "package.blood").read_text(), re.M))
        about = re.sub(rf"^`{re.escape(name)}`: ", "", about)
        about = re.split(r"(?<=[^.])\.(?= [A-Z]|$)", about)[0]
        rows.append(f"| `{folder}` | {about[:1].upper()}{about[1:]} |")
    old = page.read_text()
    new = re.sub(r"(<!-- packages -->\n).*?(<!-- end of packages -->)", lambda m: m[1] + "\n" + "\n".join(rows) + "\n\n" + m[2], old, flags=re.S)
    for top in sorted({f.split("/")[0] for f in tracked() if "/" in f}):
        if not top.startswith(".") and f"`{top}/`" not in old: problem(page, 1, f"the folder {top}/ is not in the first table")
    if new == old: return
    if check: problem(page, 1, "the table of packages is out of date: run scripts/docs.py")
    else: page.write_text(new)


# ---- names, commands and versions in the text ----

# What the pages call the things whose methods an app uses.
THINGS = {"v": ("native", "View"), "cx": ("native", "Cx"), "r": ("rig", "Rig"), "t": ("work", "Task")}
# `app.toml` is a file and no name of the package `app`.
ENDINGS = {"toml", "json", "log", "js", "sh", "html", "wasm"}
# On a page beside JavaScript, `app` is the app that its script started.
OWN_APP = {"web/README.md"}


def public_names(known):
    """The public names of each package. Those of a type are written `Type.name`."""
    out = {}
    for name, folder in known.items():
        names = out[name] = set()
        for f in (ROOT / folder).glob("*.blood"):
            if f.name.endswith("_tests.blood"): continue
            names |= set(re.findall(r"^(?:@.*\) )?pub (?:shareable )?(?:extern )?(?:fn|struct|enum|const|service|layer|bundle|trait|type) ([\w.]+)", f.read_text(), re.M))
    return out


def check_names(pages, known, files):
    """Whether what the text names in code is there: functions, constants, and what the commands run."""
    public = public_names(known)
    tops = {f.split("/")[0] for f in files if "/" in f}
    folders = {"/".join(f.split("/")[:n]) for f in files for n in range(1, f.count("/") + 1)}
    entries = {m for d in known.values() for m in re.findall(r'^    entry: "([^"]+)"', (ROOT / d / "package.blood").read_text(), re.M)}
    # Those that a page has its reader make.
    entries |= {m for page in FILES.values() for text in page.values() for m in re.findall(r'entry: "([^"]+)"', text)}
    # The folders of the apps that readers make.
    made = {"app"}
    count = 0

    def check_command(page, n, text):
        nonlocal count
        # Either a function that some package names as its `entry`, or a package by its folder.
        for entry in re.findall(r"\bblood (?:run|build) ([\w./]*\w)", text):
            count += 1
            if entry not in entries and entry not in made and f"{entry}/package.blood" not in files: problem(page, n, f"`blood` finds no {entry}")

    for page in pages:
        for n, line in prose_of(page):
            for code in re.findall(r"`([^`]+)`", line):
                check_command(page, n, code)
                # `base.select`, `cx.after(ms, msg)`, `blood show base.select`
                m = re.match(r"(?:blood show )?([a-z]\w*)\.(\w+)(?:$|[^\w/.])", code)
                if not m: continue
                of, what = m.groups()
                package, kind = THINGS.get(of, (of, ""))
                if package not in public or what == "main" or what == "blood": continue
                if (what in ENDINGS and not code[m.end(2):].startswith("(")) or (of == "app" and str(page.relative_to(ROOT)) in OWN_APP): continue
                count += 1
                if (f"{kind}.{what}" if kind else what) not in public[package]: problem(page, n, f"`{package}` has no public `{of}.{what}`")
        for n, line in shell_of(page):
            check_command(page, n, line)
            for word in re.findall(r"(?<![\w./:$~-])([\w.-]+(?:/[\w.-]+)+)", line.split("#")[0]):
                if word.split("/")[0] not in tops: continue
                count += 1
                if word not in files and word not in folders: problem(page, n, f"there is no {word}")
    return count


def shell_of(page):
    """The lines of the `sh` blocks of a page, numbered."""
    fence, shell = None, False
    for n, line in enumerate(page.read_text().split("\n"), 1):
        mark = re.match(r"\s*(`{3,}|~{3,})\s*(\S*)", line)
        if fence:
            if mark and line.strip().startswith(fence): fence = None
            elif shell: yield n, line
        elif mark: fence, shell = mark.group(1), mark.group(2) in ("sh", "bash")


def check_versions(pages, files):
    """The version of Blood that a page or a workflow names is the one in workspace.blood."""
    pin = re.search(r'toolchain: "([^"]+)"', (ROOT / "workspace.blood").read_text()).group(1)
    for page in pages:
        for n, line in prose_of(page):
            for said in re.findall(r"`(\d+\.\d+\.\d+)` at the moment", line):
                if said != pin: problem(page, n, f"workspace.blood pins {pin}, not {said}")
    for f in sorted(files):
        if not f.startswith(".github/workflows/"): continue
        for n, line in enumerate((ROOT / f).read_text().split("\n"), 1):
            if (m := re.search(r"setup-blood@\S+ # v(\S+)", line)) and m.group(1) != pin: problem(ROOT / f, n, f"workspace.blood pins {pin}, not {m.group(1)}")


# ---- a page and a gallery entry for each component ----

# Files of base/ whose functions are described on the page of another one, and those that are no component.
PART_OF = {"color_parts": "color-picker", "diff_thread": "diff-view", "rich_bubble": "rich-editor", "rich_places": "rich-editor", "rich_toolbar": "rich-editor",
           "scrollbar": "scroll-area", "selectable": "selectable-text"}
NO_COMPONENT = {"look"}  # `icon` is a drawing, and the index says how to use it


def components(root):
    """The components of base/ by the name of their page, with the functions that declare them on a view."""
    found = {}
    for f in sorted((root / "base").glob("*.blood")):
        if f.stem.endswith("_tests") or f.stem in NO_COMPONENT: continue
        fns = re.findall(r"^pub fn (\w+)(?:<[^\n(]*>)?\(\s*mut \w+: native\.View<", f.read_text(), re.M)
        if fns: found.setdefault(PART_OF.get(f.stem, f.stem.replace("_", "-")), []).extend(fns)
    return found


def check_components(root):
    """What the components lack: (the file to change, what is wrong with it)."""
    elements, out = root / "docs/elements", []
    index = elements / "README.md"
    listed = set(re.findall(r"\]\(([\w-]+)\.md\)", index.read_text())) if index.exists() else set()
    gallery = "\n".join(f.read_text() for f in sorted((root / "examples/gallery").glob("*.blood")) if f.stem != "main")
    gallery = re.sub(r"//.*", "", gallery)
    found = components(root)
    for name, fns in sorted(found.items()):
        if not (elements / f"{name}.md").exists():
            out.append((elements / f"{name}.md", f"the component `base.{fns[0]}` has no page"))
        if not any(re.search(rf"\bbase\.{fn}\b", gallery) for fn in fns):
            out.append((root / "examples/gallery", f"no page of the gallery uses `base.{fns[0]}` (docs/elements/{name}.md)"))
    pages = {p.stem for p in elements.glob("*.md")} - {"README"}
    for name in sorted((pages | found.keys()) - listed):
        out.append((index, f"the index does not link {name}.md"))
    return out


# ---- links ----

def prose_of(page):
    """The lines of a page without code blocks and comments, numbered."""
    fence, hidden = None, False
    for n, line in enumerate(page.read_text().split("\n"), 1):
        mark = re.match(r"\s*(`{3,}|~{3,})", line)
        if fence:
            if mark and line.strip().startswith(fence): fence = None
        elif mark: fence = mark.group(1)
        elif hidden: hidden = "-->" not in line
        elif line.lstrip().startswith("<!--"): hidden = "-->" not in line
        else: yield n, line


def anchors_of(page):
    """The anchors GitHub gives the headings of a page."""
    seen, out = {}, set(re.findall(r'<a (?:id|name)="([^"]+)"', page.read_text()))
    for _, line in prose_of(page):
        if m := re.match(r"#{1,6} +(.+?)\s*#*$", line):
            text = re.sub(r"!?\[([^\]]*)\]\([^)]*\)", r"\1", m.group(1))
            slug = re.sub(r"[^\w\- ]", "", text.lower()).replace(" ", "-")
            n = seen.get(slug, 0)
            seen[slug] = n + 1
            out.add(f"{slug}-{n}" if n else slug)
    return out


def check_links(pages, files):
    """Checks the links inside the repository and returns those that lead out of it."""
    folders = {"/".join(f.split("/")[:n]) for f in files for n in range(1, f.count("/") + 1)}
    # The folder of the package `app` has the name that the guides give to the reader's own.
    tops = {f.split("/")[0] for f in files if "/" in f} - {"app"}
    web, count = {}, 0
    for page in pages:
        given = {m.lower() for _, line in prose_of(page) for m in re.findall(r"^\[([^\]]+)\]:", line)}
        for n, line in prose_of(page):
            for text, to in re.findall(r"\[([^\[\]]+)\]\[([^\[\]]*)\]", re.sub(r"`[^`]*`", "``", line)):
                if (to or text).lower() not in given: problem(page, n, f"nothing says where [{to or text}] leads")
            bare = re.sub(r"`[^`]*`", "``", line)
            found = re.findall(r"\]\(\s*<?([^)\s>]+)", bare) + re.findall(r"^\[[^\]]+\]:\s*(\S+)", bare)
            found += re.findall(r'(?:href|src)="([^"]+)"', bare) + re.findall(r"<(https?://[^>]+)>", bare)
            for to in found:
                count += 1
                if to.startswith(REPO + "/issues") or to.startswith(REPO + "/pull"): continue
                if to.startswith(("http://", "https://")):
                    web.setdefault(to, (page, n))
                    continue
                if to.startswith("mailto:"): continue
                path, _, anchor = to.partition("#")
                target = (page.parent / path).resolve() if path else page
                try: at = str(target.relative_to(ROOT))
                except ValueError: at = ".."
                if at != "." and at not in files and at not in folders:
                    problem(page, n, f"there is no {to}")
                elif anchor and target.suffix == ".md" and anchor not in anchors_of(target):
                    problem(page, n, f"{path or 'this page'} has no heading for #{anchor}")
            # A path in the text, such as `native/view.blood`, is a promise as well.
            for code in re.findall(r"`([^`]+)`", line):
                if re.fullmatch(r"[\w.-]+(/[\w.-]+)*/?", code) and "/" in code and code.split("/")[0] in tops:
                    count += 1
                    here = page.parent.relative_to(ROOT).as_posix() + "/"
                    if not any(p + code.rstrip("/") in files | folders for p in ("", here)): problem(page, n, f"there is no `{code}`")
    return web, count


def reach(url):
    """Why a link to another site is dead, None if it is not, or `untold` if the site turns programs away."""
    for method in ("HEAD", "GET"):
        try:
            ask = urllib.request.Request(url.partition("#")[0], method=method, headers={"User-Agent": "Mozilla/5.0 (link check)"})
            with urllib.request.urlopen(ask, timeout=20): return None
        except urllib.error.HTTPError as e:
            why = "untold" if e.code in (403, 429) else f"answers {e.code}"
        except Exception as e: why = str(e)
    return why


def follow(page, folder, commands):
    """Runs commands one after the other. The first that fails is a problem of the page."""
    for command in commands:
        print(" ".join(map(str, command)), flush=True)
        if subprocess.run(command, cwd=folder).returncode:
            problem(page, 1, f"the app made from this page fails at `{' '.join(map(str, command))}`")
            return False
    return True


def write_files(there, texts):
    for name, text in texts.items():
        (there / name).parent.mkdir(parents=True, exist_ok=True)
        (there / name).write_text(text)


def make_app(folder, page):
    """Makes the app of the page with `blood-native`, and puts the page's files into it."""
    tool, app = folder / "blood-native", folder / "my_app"
    if not follow(page, ROOT, [["blood", "build", "blood_native.main", "--dev", "-o", tool]]): return
    # From this checkout instead of GitHub, so that it is this version of the library that is tried.
    if not follow(page, folder, [[tool, "new", app, "--template", "counter", "--source", ROOT], [tool, "add", "base", "--app", app]]): return
    write_files(app, FILES[page])
    follow(page, app, [[tool, "test"], [tool, "check"], [tool, "package"]])


def make_app_beside(there, page, first):
    """Puts a copy of the last commit where the page has its submodule, with the app of the first page beside it."""
    subprocess.run(["git", "clone", "-q", "--shared", ROOT, there / "blood-native"], check=True)
    write_files(there, FILES[page] | {f"app/{name}": text for name, text in FILES[first].items()})
    # The first page has no `main`, as the tool writes one. This is the page's.
    start = next(t for kind, _, _, t in parts_of(page) if kind == "code" and t[0].startswith("pub fn main("))
    write_files(there, {"app/start.blood": "\n".join(["namespace my_app", "", *start, ""])})
    follow(page, there, [["blood", *c.split()] for c in ("pkg lock", "check app", "test app", "build my_app.main -o counter")])


def main():
    ask = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ask.add_argument("--check", action="store_true", help="change nothing, fail if docs/samples/ is out of date")
    ask.add_argument("--web", action="store_true", help="also ask the web about links to other sites")
    ask.add_argument("--app", action="store_true", help="make the apps of docs/first-app.md and docs/project-structure.md from the last commit, and test and build them")
    ask = ask.parse_args()
    files = tracked()
    known = packages(files)
    pages = sorted(ROOT / f for f in files if f.endswith(".md"))
    ours = [p for p in pages if p == ROOT / "README.md" or ROOT / "docs" in p.parents]
    write_packages(known, ask.check)
    for file, text in check_components(ROOT): problem(file, 1, text)
    made = write_samples(ours, known, ask.check)
    names = check_names(pages, known, files)
    check_versions(ours, files)
    web, links = check_links(pages, tracked())
    asked = " not asked"
    if ask.web:
        untold = 0
        with concurrent.futures.ThreadPoolExecutor(8) as pool:
            for (url, (page, n)), why in zip(web.items(), pool.map(reach, web)):
                if why == "untold":
                    untold += 1
                    print(f"cannot tell: {url} turns programs away")
                elif why: problem(page, n, f"{url} {why}")
        asked = f", {untold} of them not told" if untold else ""
    if ask.app:
        with tempfile.TemporaryDirectory() as folder:
            make_app(pathlib.Path(folder), ROOT / "docs/first-app.md")
        with tempfile.TemporaryDirectory() as folder:
            make_app_beside(pathlib.Path(folder), ROOT / "docs/project-structure.md", ROOT / "docs/first-app.md")
    print("\n".join(problems) or f"ok: samples of {made} pages, {names} names and commands, {links} links in {len(pages)} pages, {len(web)} other sites{asked}")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
