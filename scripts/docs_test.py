#!/usr/bin/env python3
"""Tests of scripts/docs.py, that each kind of mistake in a page is found and a page without one passes."""
import contextlib, io, pathlib, subprocess, sys, tempfile, unittest

sys.dont_write_bytecode = True
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import docs

PAGE = """# A page

```blood
pub fn draw(mut v: native.View<None>) { v.text("a", "b") }
```

See [the other](docs/other.md#second-part), `native/view.blood`, `v.text(key, text)` and `native.id`.

```sh
blood run tasks.main -- --all   # examples/none is only said here
scripts/go.sh
```
"""
FILES = {
    "README.md": PAGE,
    "docs/other.md": "# Other\n\n## Second part\n\n```text\n[no link](nowhere.md)\n```\n",
    "docs/dev/repository-map.md": "`native/` `docs/` `scripts/` `examples/`\n\n<!-- packages -->\n<!-- end of packages -->\n",
    "native/package.blood": 'Package { name: "native" }\n',
    "native/view.blood": "pub fn View.text<Msg>() {}\npub fn id(path: [str]) -> u64 { 0 }\nfn hidden() {}\n",
    "examples/tasks/package.blood": 'Package {\n    name: "tasks"\n    entry: "tasks.main"\n}\n',
    "scripts/go.sh": "",
    "workspace.blood": 'Workspace { toolchain: "1.2.3" }\n',
}


class Docs(unittest.TestCase):
    def run_on(self, changes={}, check=True):
        """What the script says about a small repository with `changes` made after its samples were written."""
        with tempfile.TemporaryDirectory() as folder:
            docs.ROOT = pathlib.Path(folder).resolve()
            docs.SAMPLES = docs.ROOT / "docs/samples"
            subprocess.run(["git", "init", "-q", folder], check=True)
            self.write(FILES)
            code, said = self.run_script()
            self.assertEqual(code, 0, said)
            self.write(changes)
            before = {p: p.read_bytes() for p in docs.ROOT.rglob("*") if p.is_file()}
            code, said = self.run_script(*(["--check"] if check else []))
            if check: self.assertEqual(before, {p: p.read_bytes() for p in docs.ROOT.rglob("*") if p.is_file()}, "--check wrote something")
            self.assertEqual(code, 0 if said.startswith("ok") else 1, said)
            return said

    def write(self, files):
        for name, text in files.items():
            path = docs.ROOT / name
            path.parent.mkdir(parents=True, exist_ok=True)
            if text is None: path.unlink()
            else: path.write_text(text)

    def run_script(self, *args):
        docs.problems.clear()
        docs.FILES.clear()
        out, was = io.StringIO(), sys.argv
        sys.argv = ["docs.py", *args]
        try:
            with contextlib.redirect_stdout(out): code = docs.main()
        finally: sys.argv = was
        return code, out.getvalue().strip()

    def finds(self, more, *words):
        """With `more` at the end of README.md the script says all `words`."""
        said = self.run_on({"README.md": PAGE + "\n" + more + "\n"})
        for w in words: self.assertIn(w, said)

    def test_a_good_page_passes(self):
        self.assertRegex(self.run_on(), r"^ok: samples of 1 pages")

    def test_links(self):
        self.finds("[x](docs/none.md)", "README.md:14: there is no docs/none.md")
        self.finds("[x](docs/other.md#none)", "no heading for #none")
        self.finds("[x](../../etc/passwd)", "there is no ../../etc/passwd")
        self.finds("[x][nobody]", "nothing says where [nobody] leads")
        self.finds("[x][it]\n\n[it]: docs/other.md", "ok:")
        self.finds("`native/none.blood`", "there is no `native/none.blood`")

    def test_a_file_that_goes_is_missed(self):
        self.assertIn("there is no docs/other.md", self.run_on({"docs/other.md": None}))

    def test_names(self):
        self.finds("`v.txt(key)`", "`native` has no public `v.txt`")
        self.finds("`native.hidden`", "`native` has no public `native.hidden`")
        self.finds("`blood show native.none`", "`native` has no public `native.none`")
        said = self.run_on({"native/live.blood": "pub bundle Live = { Wire }\npub shareable extern service Wire {}\n", "README.md": PAGE + "\n`native.Live`, `native.Wire`\n"})
        self.assertRegex(said, r"^ok:")

    def test_a_file_is_no_name(self):
        files = {"app/package.blood": 'Package { name: "app" }\n', "README.md": PAGE + "\n`app.toml` and `app.send`\n", "web/README.md": "`app.send(name)`\n"}
        said = self.run_on(files)
        self.assertIn("README.md:14: `app` has no public `app.send`", said)
        self.assertNotIn("app.toml", said)
        self.assertNotIn("web/README.md", said)

    def test_commands(self):
        self.finds("`blood run nobody.main`", "`blood` finds no nobody.main")
        self.finds("```sh\nblood build nobody.main -o x\n```", "`blood` finds no nobody.main")
        self.finds("`blood run examples/tasks -- x`", "ok:")
        self.finds("`blood run examples/none`", "`blood` finds no examples/none")
        self.finds("```sh\nscripts/none.sh\n```", "there is no scripts/none.sh")

    def test_samples(self):
        self.finds("```blood\npub fn more() {}\n```", "docs/samples/front/samples.blood:1: out of date")
        self.finds("```\nwhat is it\n```", "say what this block holds")
        self.finds("```Blood\npub fn more() {}\n```", "small letters")
        self.finds("> ```blood\n> pub fn more() {}\n> ```", "on a line of its own")
        self.finds("- ```blood\n  pub fn more() {}\n  ```", "on a line of its own")
        self.finds("```blood\npub fn more() {}", "this block has no end")
        self.finds("<!-- blood: in fn x() -->", "has no sample after it")
        self.finds("<!-- blood: what is this -->", "no such instruction: what")

    def test_a_sentence_more_changes_no_sample(self):
        self.assertRegex(self.run_on({"README.md": PAGE.replace("```blood", "A sentence.\n\nAnother one.\n\n```blood")}), "^ok")

    def test_manifests(self):
        self.finds('```blood\nPackage { deps: [Dep { name: "nothing" }] }\n```', "has no package `nothing`", "the samples use `native`")
        self.finds('```blood\nWorkspace { members: ["blood-native/*"], toolchain: "1.0.0" }\n```', "the toolchain is not the one")
        self.finds('```blood\nWorkspace { members: ["app"], toolchain: "1.2.3" }\n```', "native is needed, and no member")
        # The app does not use `extra`, but a member does.
        said = self.run_on({
            "README.md": PAGE + '\n```blood\nWorkspace { members: ["blood-native/*"], toolchain: "1.2.3" }\n```\n',
            "more/package.blood": 'Package { name: "more", deps: [Dep { name: "extra" }] }\n',
            "more/extra/package.blood": 'Package { name: "extra" }\n',
        })
        self.assertIn("more/extra is needed, and no member", said)

    def test_grants(self):
        page = PAGE + '\n```blood\nPackage { deps: [\n    Dep { name: "native" }\n    Dep { name: "base"%s }\n] }\n```\n'
        base = {"packages/base/package.blood": 'Package { name: "base" }\n'}
        self.assertIn("an app that uses `base` has to write caps: [.Env], allow_ffi: true", self.run_on({"README.md": page % "", **base}))
        self.assertNotIn("has to write", self.run_on({"README.md": page % docs.GRANTS["base"], **base}))

    def test_versions(self):
        self.finds("Blood is `1.2.2` at the moment.", "workspace.blood pins 1.2.3, not 1.2.2")
        flow = {".github/workflows/linux.yml": "      - uses: a/setup-blood@0123 # v1.2.2\n"}
        self.assertIn("linux.yml:1: workspace.blood pins 1.2.3", self.run_on(flow))

    def test_it_writes_what_is_out_of_date(self):
        more = PAGE + "\n```blood\npub fn more() {}\n```\n"
        self.assertRegex(self.run_on({"README.md": more, "docs/a page.md": "[näher](<other.md>)\n", "docs/größe.md": "[hier](größe.md)\n"}, check=False), "^ok")


BUTTON = "pub fn button<Msg>(mut v: native.View<Msg>, key: str) {}\n"


class Components(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.root = pathlib.Path(folder.name)
        self.write("base/button.blood", BUTTON)
        self.write("docs/elements/button.md", "# Button\n")
        self.write("docs/elements/README.md", "[Button](button.md)\n")
        self.write("examples/gallery/button.blood", 'base.button(mut v, "a")\n')

    def write(self, name, text):
        (self.root / name).parent.mkdir(parents=True, exist_ok=True)
        (self.root / name).write_text(text)

    def lacks(self):
        return [(str(f.relative_to(self.root)), text) for f, text in docs.check_components(self.root)]

    def test_complete(self):
        self.assertEqual(self.lacks(), [])

    def test_no_page(self):
        (self.root / "docs/elements/button.md").unlink()
        self.assertEqual(self.lacks(), [("docs/elements/button.md", "the component `base.button` has no page")])

    def test_not_in_the_index(self):
        self.write("docs/elements/README.md", "nothing\n")
        self.assertEqual(self.lacks(), [("docs/elements/README.md", "the index does not link button.md")])

    def test_a_page_without_a_component_is_listed_too(self):
        self.write("docs/elements/field.md", "# Field\n")
        self.assertEqual(self.lacks(), [("docs/elements/README.md", "the index does not link field.md")])

    def test_not_in_the_gallery(self):
        # Neither a comment nor the file that the script writes counts, nor a longer name.
        self.write("examples/gallery/button.blood", '// base.button\nbase.button_row(mut v, "a")\n')
        self.write("examples/gallery/main.blood", "base.button\n")
        self.assertEqual(self.lacks(), [("examples/gallery", "no page of the gallery uses `base.button` (docs/elements/button.md)")])

    def test_parts_count_for_their_page(self):
        self.write("base/scrollbar.blood", "pub fn scrollbar(\n    mut v: native.View<u64>, key: str,\n) {}\n")
        self.write("base/scrollbar_tests.blood", "pub fn helper(mut v: native.View<u64>) {}\n")
        self.write("base/look.blood", "pub fn icon(mut v: native.View<u64>) {}\n")
        self.write("base/dates.blood", "pub fn days(n: u64) -> u64 { n }\n")
        self.assertEqual(sorted(docs.components(self.root)), ["button", "scroll-area"])


if __name__ == "__main__":
    unittest.main()
