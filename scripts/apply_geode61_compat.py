#!/usr/bin/env python3
"""Apply small Geode 6.1.0 / Geometry Dash 2.2091 source API fixes."""
from pathlib import Path
import sys

root = Path(sys.argv[1] if len(sys.argv) > 1 else "build-source").resolve()

def replace_once(relative_path: str, old: str, new: str) -> None:
    path = root / relative_path
    source = path.read_text(encoding="utf-8")
    count = source.count(old)
    if count != 1:
        raise SystemExit(
            f"{relative_path}: expected exactly one compatibility target, found {count}"
        )
    path.write_text(source.replace(old, new, 1), encoding="utf-8")

replace_once(
    "src/core/Engine.cpp",
    "bool init(GJGameLevel* level, bool a, bool b) {\n"
    "        if (!PlayLayer::init(level, a, b)) return false;",
    "bool init(GJGameLevel* level, bool a) {\n"
    "        if (!PlayLayer::init(level, a)) return false;",
)
replace_once(
    "src/vis/Layout.cpp",
    "bool init(GJGameLevel* level, bool a, bool b) {",
    "bool init(GJGameLevel* level, bool a) {",
)
replace_once(
    "src/vis/Layout.cpp",
    "bool ok = PlayLayer::init(level, a, b);",
    "bool ok = PlayLayer::init(level, a);",
)
print("Applied GD 2.2091 PlayLayer::init two-argument compatibility fixes.")
