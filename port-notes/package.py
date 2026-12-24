#!/usr/bin/env python3
"""package.py [slug]: one work package of the port (goal, features, nsh's sources, folders, what it needs), or all names."""
import json, os, sys
P = json.load(open(os.path.join(os.path.dirname(os.path.realpath(__file__)), 'briefs', 'packages.json')))
for p in P:
    if len(sys.argv) < 2: print(f"machine {p['m']}, wave {p['wave']}: {p['name']} ({p['slug']})")
    elif sys.argv[1] in (p['slug'], p['name']): print(json.dumps(p, indent=1, ensure_ascii=False))
