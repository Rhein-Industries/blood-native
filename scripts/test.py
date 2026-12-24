#!/usr/bin/env python3
"""Runs all tests of the workspace, a few packages at a time.

In one run they take more than 9 GB of memory, which many machines do not have. A part stays far below that. Every
package is in exactly one part, so nothing is left out, and the last line adds up what `blood test` counted.

    scripts/test.py           all of them
    scripts/test.py --show    only prints the parts
    scripts/test.py --timeout 120
                              hands on what else is written to `blood test`: here more time for each test, as on a
                              slow or busy machine
    MOST=600 scripts/test.py  smaller parts, for a machine with little memory (1300 tests by default)
"""
import os, pathlib, re, subprocess, sys

ROOT = pathlib.Path(__file__).resolve().parent.parent


def parts(most):
    files = subprocess.run(["git", "ls-files", "-co", "--exclude-standard"], cwd=ROOT, text=True, capture_output=True, check=True).stdout.splitlines()
    folders = sorted(f.rpartition("/")[0] for f in files if f.endswith("/package.blood"))
    counts = dict.fromkeys(folders, 0)
    for f in files:
        if not f.endswith(".blood") or not (ROOT / f).exists(): continue
        own = max((d for d in folders if f.startswith(d + "/")), key=len, default=None)
        if own: counts[own] += len(re.findall(r"^\s*(?:test|prop)\b", (ROOT / f).read_text(), re.M))
    out, size = [], 0
    for d in folders:
        # `base` compiles nearly everything, so it goes alone.
        if not out or size + counts[d] > most or "base" in (d, out[-1][-1]): out.append([]); size = 0
        out[-1].append(d)
        size += counts[d]
    return out


def main():
    groups = parts(int(os.environ.get("MOST", "1300")))
    if "--show" in sys.argv:
        print("\n".join(" ".join(g) for g in groups))
        return 0
    total, failed = {}, []
    for g in groups:
        print("blood test", *g, *sys.argv[1:], flush=True)
        run = subprocess.Popen(["blood", "test", *g, *sys.argv[1:]], cwd=ROOT, text=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, encoding="utf-8", errors="replace")
        last = ""
        for line in run.stdout:
            print(line, end="", flush=True)
            if "picked=" in line: last = line
        code = run.wait()
        for name, n in re.findall(r"(\w+)=(\d+)", last): total[name] = total.get(name, 0) + int(n)
        if code or not last: failed.append(" ".join(g))
    print("FAILED: blood test " + "\nFAILED: blood test ".join(failed) if failed else "ok", " ".join(f"{k}={v}" for k, v in total.items()), f"parts={len(groups)}")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
