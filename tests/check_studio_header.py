"""Fail before configuring/compiling if the Studio header navigation collides."""
from pathlib import Path
import re

source = (Path(__file__).resolve().parents[1] / "Source/CosmosStudioUI.h").read_text(encoding="utf-8")
nav = re.search(r"for\(int j=0;j<(\d+);\+\+j\)nav\[j\]\.setBounds\((\d+)\+j\*(\d+),(\d+),(\d+),(\d+)\);", source)
assert nav, "Studio nav geometry changed: update this preflight test"
count, x, pitch, y, width, height = map(int, nav.groups())
decl = re.search(r"std::array<juce::TextButton,(\d+)> nav;", source)
assert decl and int(decl.group(1)) == count, "Studio tab count mismatch"
assert count == 9, "Expected all nine Studio tabs"
rects = [(f"nav {j}", x + j * pitch, y, width, height) for j in range(count)]
for name in ("expert", "patchName", "master"):
    m = re.search(r"\b" + name + r"\.setBounds\((\d+),(\d+),(\d+),(\d+)\);", source)
    assert m, f"Missing {name} header geometry"
    rects.append((name, *map(int, m.groups())))
for i, (name, x, y, w, h) in enumerate(rects):
    assert 280 <= x and 0 <= y and x + w <= 1200 and y + h <= 760, f"{name} outside Studio header"
    assert w > 0 and h > 0
    for name2, x2, y2, w2, h2 in rects[i+1:]:
        assert not (x < x2+w2 and x2 < x+w and y < y2+h2 and y2 < y+h), f"Header overlap: {name} / {name2}"
print(f"Studio header preflight: {count} tabs and Expert/preset/master, no overlap")
