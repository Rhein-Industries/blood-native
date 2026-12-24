#!/usr/bin/env python3
# Ported from nsh crates/xtask/src/emoji.rs (Apache-2.0, Copyright 2026 Longbridge), changed.
"""Writes emoji_table.blood.

    python3 -I emoji.py data.json emoji-test.txt > ../emoji_table.blood

`data.json` is `en/data.json` of the npm package emojibase-data (MIT), whose names and keywords
come from Unicode CLDR. `emoji-test.txt` is Unicode's own list of the same version,
https://www.unicode.org/Public/<version>/emoji/emoji-test.txt: the sequences, their order, groups
and versions must agree with it.
"""

import json
import re
import sys

# emojibase's groups by number, as emoji-test.txt names them. The bare skin tones are left out.
GROUPS = [
    "Smileys & Emotion", "People & Body", "Component", "Animals & Nature", "Food & Drink",
    "Travel & Places", "Activities", "Objects", "Symbols", "Flags",
]
COMPONENT = 2
TONES = "\U0001F3FB\U0001F3FC\U0001F3FD\U0001F3FE\U0001F3FF"


def unicode_list(path):
    """The fully qualified emoji without a skin tone, with their group and version, in order."""
    out = []
    group = version = ""
    for line in open(path, encoding="utf-8"):
        if line.startswith("# Version:"):
            version = line.split(":")[1].strip()
        if line.startswith("# group:"):
            group = line.split(":")[1].strip()
        found = re.match(r"([0-9A-F ]+?)\s*; fully-qualified\s*# \S+ E(\d+\.\d+) ", line)
        if found:
            text = "".join(chr(int(c, 16)) for c in found[1].split())
            if not any(t in text for t in TONES):
                out.append((text, group, float(found[2])))
    return version, out


def light_form(entry):
    """The emoji with the light skin tone on every person, or "" if it takes none. The other tones
    must be the same with the modifier swapped, since that is how a picker makes them."""
    if "skins" not in entry:
        return ""
    forms = {}
    for skin in entry["skins"]:
        tones = skin["tone"] if isinstance(skin["tone"], list) else [skin["tone"]]
        if len(set(tones)) == 1:
            forms[tones[0]] = skin["emoji"]
    light = forms[1]
    for i, tone in enumerate(TONES):
        assert TONES[0] in light and forms[i + 1] == light.replace(TONES[0], tone), entry["emoji"]
    return light


def main():
    entries = [e for e in json.load(open(sys.argv[1], encoding="utf-8")) if e.get("group", COMPONENT) != COMPONENT]
    entries.sort(key=lambda e: e["order"])
    version, expected = unicode_list(sys.argv[2])
    ours = [(e["emoji"], GROUPS[e["group"]], float(e["version"])) for e in entries]
    assert ours == expected, [(a, b) for a, b in zip(ours, expected) if a != b][:5]
    lines = []
    for e in entries:
        name = e["label"]
        # A keyword inside the name finds nothing more.
        words = [w for w in e.get("tags", []) if w.lower() not in name.lower()]
        line = "|".join([e["emoji"], str(e["group"]), f'{e["version"]:g}', light_form(e), name, ",".join(words)])
        assert line.count("|") == 5 and line.count(",") == name.count(",") + max(len(words) - 1, 0)
        assert '"' not in line and "\n" not in line
        lines.append(line)
    print(f"""\
// Written by data/emoji.py from emojibase-data (MIT, Copyright 2017-2019 Miles Johnson). The names and
// keywords come from Unicode CLDR (Unicode License v3). See data/emoji.LICENSE.txt.
namespace pickers

/// The version of Unicode's emoji the table holds.
pub const EMOJI_VERSION: Version = Version {{ major: {version.split(".")[0]}, minor: {version.split(".")[1]} }}

/// A line for each emoji: the emoji, its group, the version that added it, its form with the light
/// skin tone, its name and its keywords. `EmojiCatalog.parse` reads it.
pub const EMOJI_TABLE: str = r#"{chr(10).join(lines)}"#""")


main()
