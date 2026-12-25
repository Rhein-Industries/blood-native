#!/usr/bin/env python3
"""Tests of scripts/test.py: every test is in one part, and no part gets too large."""
import importlib.util, pathlib, subprocess, sys, tempfile, unittest

sys.dont_write_bytecode = True
# By its path, as Python has a module `test` of its own.
spec = importlib.util.spec_from_file_location("parts", pathlib.Path(__file__).resolve().parent / "test.py")
script = importlib.util.module_from_spec(spec)
spec.loader.exec_module(script)


class Parts(unittest.TestCase):
    def parts(self, packages, most):
        """The parts of a repository with these packages: for each the number of tests in its files."""
        with tempfile.TemporaryDirectory() as folder:
            script.ROOT = pathlib.Path(folder)
            subprocess.run(["git", "init", "-q", folder], check=True)
            for name, files in packages.items():
                (script.ROOT / name).mkdir(parents=True)
                (script.ROOT / name / "package.blood").write_text("Package {}\n")
                for i, n in enumerate(files): (script.ROOT / name / f"größe{i}.blood").write_text('fn test() {}\ntest "a" { assert true }\n' * n)
            return script.parts(most)

    def test_small_ones_share_a_part(self):
        self.assertEqual(self.parts({"a": [3], "b": [4], "c": [5]}, 10), [["a", "b"], ["c"]])

    def test_a_large_one_is_split_by_its_files(self):
        parts = self.parts({"a": [1], "b": [4, 3, 2, 2, 1, 0], "c": [1]}, 12)
        self.assertEqual(parts, [["b/größe0.blood"], ["b/größe1.blood", "b/größe4.blood"], ["b/größe2.blood", "b/größe3.blood"], ["a", "c"]])

    def test_a_package_inside_another_counts_once(self):
        self.assertEqual(self.parts({"a": [1], "a/in": [2]}, 10), [["a", "a/in"]])

    def test_one_without_tests_is_left_out(self):
        self.assertEqual(self.parts({"a": [0], "b": [1]}, 10), [["b"]])
        self.assertEqual(self.parts({"a": [0]}, 10), [])


if __name__ == "__main__":
    unittest.main()
