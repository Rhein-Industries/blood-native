#!/usr/bin/env python3
"""Runs `blood lint` on the whole workspace and says what it finds in our own code.

`blood lint` looks at the packages it fetched as well, and fails for them, which nobody can repair here. This leaves them
out. It fails for warnings; advice is only shown.

    scripts/lint.py            all of it
    scripts/lint.py --of FILE  reads what `blood lint` said from a file instead
"""
import pathlib, re, subprocess, sys

ROOT = pathlib.Path(__file__).resolve().parent.parent


def ours(said, packages):
    """The findings in packages of the workspace, as (is it only advice, line), and how many are in others."""
    found, others = [], 0
    for line in said.splitlines():
        m = re.match(r"(\S+?):(?:\d+:\d+:)? (\w+) lint\[", line)
        if not m: continue
        # A finding about a type names the type and no file.
        place = m.group(1)
        if place.startswith(".blood/") or place.startswith("/") or ("/" not in place and place.split(".")[0] not in packages): others += 1
        else: found.append((m.group(2) == "advice", line))
    return found, others


def main():
    files = subprocess.run(["git", "ls-files", "-z", "-co", "--exclude-standard"], cwd=ROOT, text=True, capture_output=True, check=True).stdout.split("\0")
    packages = {m for f in files if f.endswith("package.blood") and (ROOT / f).exists() for m in re.findall(r'^(?:Package \{|\s*) *name:\s*"([^"]+)"', (ROOT / f).read_text(), re.M)}
    if sys.argv[1:2] == ["--of"]: code, said = 1, pathlib.Path(sys.argv[2]).read_text()
    else:
        run = subprocess.run(["blood", "lint"], cwd=ROOT, text=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, encoding="utf-8", errors="replace")
        code, said = run.returncode, run.stdout
    found, others = ours(said, packages)
    if code and not found and not others:
        # It did not get as far as looking.
        print(said)
        return code
    for _, line in found: print(line)
    bad = sum(not advice for advice, _ in found)
    print(f"{'FAILED' if bad else 'ok'}: {bad} warnings, {len(found) - bad} times advice, {others} findings in fetched packages left out")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
