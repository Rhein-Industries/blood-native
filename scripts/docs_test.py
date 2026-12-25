#!/usr/bin/env python3
"""Tests the check of scripts/docs.py that each component has a page and a gallery entry."""
import pathlib, sys, tempfile, unittest

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import docs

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
