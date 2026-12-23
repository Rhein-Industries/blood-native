#!/usr/bin/env python3
"""Writes packages/icons/icons.blood from Lucide's SVG files.

    scripts/icons.py DIR_WITH_SVG_FILES

Get the files with `npm pack lucide-static` and unpack them. To add an icon, add its name to
scripts/icons.txt and run this again. Every shape becomes a path of absolute `M`, `L`, `C` and `Z`,
which is all that the package has to read.
"""
import math, re, sys, pathlib
from xml.etree import ElementTree

def num(x):
    s = f"{x:.2f}".rstrip("0").rstrip(".")
    return "0" if s in ("-0", "") else s

def arc(x1, y1, rx, ry, turn, large, sweep, x2, y2):
    """An SVG arc as cubics (SVG 1.1, appendix F.6)."""
    if (x1, y1) == (x2, y2): return []
    if rx == 0 or ry == 0: return [("L", x2, y2)]
    rx, ry, p = abs(rx), abs(ry), math.radians(turn)
    c, s = math.cos(p), math.sin(p)
    dx, dy = (x1 - x2) / 2, (y1 - y2) / 2
    a, b = c * dx + s * dy, -s * dx + c * dy
    k = a * a / (rx * rx) + b * b / (ry * ry)
    if k > 1: rx, ry = rx * math.sqrt(k), ry * math.sqrt(k)
    q = (rx * ry) ** 2 - (rx * b) ** 2 - (ry * a) ** 2
    q = math.sqrt(max(q, 0) / ((rx * b) ** 2 + (ry * a) ** 2)) * (-1 if large == sweep else 1)
    cx, cy = q * rx * b / ry, -q * ry * a / rx
    ox, oy = c * cx - s * cy + (x1 + x2) / 2, s * cx + c * cy + (y1 + y2) / 2
    t1 = math.atan2((b - cy) / ry, (a - cx) / rx)
    dt = math.atan2((-b - cy) / ry, (-a - cx) / rx) - t1
    if sweep and dt < 0: dt += 2 * math.pi
    if not sweep and dt > 0: dt -= 2 * math.pi
    n = max(1, math.ceil(abs(dt) / (math.pi / 2) - 1e-6))
    step, out = dt / n, []
    h = 4 / 3 * math.tan(step / 4)
    at = lambda u, v: (c * rx * u - s * ry * v + ox, s * rx * u + c * ry * v + oy)
    for i in range(n):
        t, e = t1 + i * step, t1 + (i + 1) * step
        p1 = at(math.cos(t) - h * math.sin(t), math.sin(t) + h * math.cos(t))
        p2 = at(math.cos(e) + h * math.sin(e), math.sin(e) - h * math.cos(e))
        out.append(("C", *p1, *p2, *(at(math.cos(e), math.sin(e)) if i < n - 1 else (x2, y2))))
    return out

def path(d):
    toks = re.findall(r"[a-zA-Z]|[-+]?(?:\d+\.?\d*|\.\d+)(?:[eE][-+]?\d+)?", d)
    out, i, x, y, sx, sy, cmd, last = [], 0, 0, 0, 0, 0, "", None
    # Arc flags may be written without a space after them, so read `a` by hand.
    src, pos = d, 0
    def ws():
        nonlocal pos
        while pos < len(src) and src[pos] in " ,\t\n\r": pos += 1
    def n():
        nonlocal pos
        ws(); m = re.compile(r"[-+]?(?:\d+\.?\d*|\.\d+)(?:[eE][-+]?\d+)?").match(src, pos)
        pos = m.end(); return float(m.group())
    def flag():
        nonlocal pos
        ws(); pos += 1; return src[pos - 1] == "1"
    while True:
        ws()
        if pos >= len(src): break
        if src[pos].isalpha(): cmd = src[pos]; pos += 1
        elif cmd in "Mm": cmd = "L" if cmd == "M" else "l"
        r, k = cmd.islower(), cmd.upper()
        bx, by = (x, y) if r else (0, 0)
        ctrl = None
        if k == "Z": out.append(("Z",)); x, y = sx, sy
        elif k == "M": x, y = bx + n(), by + n(); sx, sy = x, y; out.append(("M", x, y))
        elif k == "L": x, y = bx + n(), by + n(); out.append(("L", x, y))
        elif k == "H": x = bx + n(); out.append(("L", x, y))
        elif k == "V": y = by + n(); out.append(("L", x, y))
        elif k in "CS":
            if k == "C": a = (bx + n(), by + n())
            else: a = (2 * x - last[1], 2 * y - last[2]) if last and last[0] == "C" else (x, y)
            b = (bx + n(), by + n()); x, y = bx + n(), by + n()
            out.append(("C", *a, *b, x, y)); ctrl = ("C", *b)
        elif k in "QT":
            if k == "Q": q = (bx + n(), by + n())
            else: q = (2 * x - last[1], 2 * y - last[2]) if last and last[0] == "Q" else (x, y)
            ex, ey = bx + n(), by + n()
            out.append(("C", x + 2 / 3 * (q[0] - x), y + 2 / 3 * (q[1] - y), ex + 2 / 3 * (q[0] - ex), ey + 2 / 3 * (q[1] - ey), ex, ey))
            x, y = ex, ey; ctrl = ("Q", *q)
        elif k == "A":
            rx, ry, turn = n(), n(), n(); la, sw = flag(), flag(); ex, ey = bx + n(), by + n()
            out += arc(x, y, rx, ry, turn, la, sw, ex, ey); x, y = ex, ey
        else: raise ValueError(cmd)
        last = ctrl
    return out

def ring(cx, cy, rx, ry):
    return path(f"M{cx - rx} {cy}A{rx} {ry} 0 1 0 {cx + rx} {cy}A{rx} {ry} 0 1 0 {cx - rx} {cy}Z")

def shapes(file):
    out = []
    for e in ElementTree.parse(file).getroot():
        t, g = e.tag.split("}")[-1], lambda k, d=0.0: float(e.get(k, d))
        if t == "path": out += path(e.get("d"))
        elif t == "circle": out += ring(g("cx"), g("cy"), g("r"), g("r"))
        elif t == "ellipse": out += ring(g("cx"), g("cy"), g("rx"), g("ry"))
        elif t == "line": out += [("M", g("x1"), g("y1")), ("L", g("x2"), g("y2"))]
        elif t in ("polyline", "polygon"):
            p = [float(v) for v in re.split(r"[ ,]+", e.get("points").strip())]
            out += [("M" if i == 0 else "L", p[i], p[i + 1]) for i in range(0, len(p), 2)]
            if t == "polygon": out.append(("Z",))
        elif t == "rect":
            x, y, w, h = g("x"), g("y"), g("width"), g("height"); r = float(e.get("rx") or e.get("ry") or 0)
            out += path(f"M{x + r} {y}H{x + w - r}A{r} {r} 0 0 1 {x + w} {y + r}V{y + h - r}A{r} {r} 0 0 1 {x + w - r} {y + h}"
                        f"H{x + r}A{r} {r} 0 0 1 {x} {y + h - r}V{y + r}A{r} {r} 0 0 1 {x + r} {y}Z")
        elif t not in ("title", "desc"): raise ValueError(f"{file}: {t}")
    return " ".join(" ".join([s[0]] + [num(v) for v in s[1:]]) for s in out)

here = pathlib.Path(__file__).resolve().parent
names = sorted(set((here / "icons.txt").read_text().split()))
out = ["// Written by scripts/icons.py from Lucide (ISC, Copyright 2026 Lucide Icons and Contributors; some icons",
       "// from Feather, MIT, Copyright 2013-present Cole Bemis). See NOTICE. Do not edit by hand.",
       "/// The icons, drawn on a square of 24 with lines 2 wide.", "namespace icons", ""]
for n in names:
    out.append(f'pub const {n.replace("-", "_").upper()}: Icon = Icon {{ name: "{n}", path: "{shapes(pathlib.Path(sys.argv[1]) / (n + ".svg"))}" }}')
(here.parent / "packages/icons/icons.blood").write_text("\n".join(out) + "\n")
print(len(names), "icons")
