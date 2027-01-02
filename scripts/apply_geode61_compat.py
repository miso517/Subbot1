#!/usr/bin/env python3
"""Apply checked Geode 6.1.0 / Geometry Dash 2.2091 source API fixes."""
from pathlib import Path
import json
import sys

root = Path(sys.argv[1] if len(sys.argv) > 1 else "build-source").resolve()

def replace_once(relative_path: str, old: str, new: str) -> None:
    path = root / relative_path
    source = path.read_text(encoding="utf-8")
    count = source.count(old)
    if count != 1:
        raise SystemExit(
            f"{relative_path}: expected exactly one compatibility target, found {count}: {old!r}"
        )
    path.write_text(source.replace(old, new, 1), encoding="utf-8")

# Geometry Dash 2.2091 PlayLayer::init takes (GJGameLevel*, bool).
replace_once("src/core/Engine.cpp",
    "bool init(GJGameLevel* level, bool a, bool b) {\n"
    "        if (!PlayLayer::init(level, a, b)) return false;",
    "bool init(GJGameLevel* level, bool a) {\n"
    "        if (!PlayLayer::init(level, a)) return false;")
replace_once("src/vis/Layout.cpp",
    "bool init(GJGameLevel* level, bool a, bool b) {",
    "bool init(GJGameLevel* level, bool a)")
replace_once("src/vis/Layout.cpp",
    "bool ok = PlayLayer::init(level, a, b);",
    "bool ok = PlayLayer::init(level, a);")

# Geode 6.1 uses asp::Duration and std::filesystem paths in these APIs.
replace_once("src/core/Updater.cpp", "#include <fstream>",
    "#include <fstream>\n#include <filesystem>")
replace_once("src/core/Updater.cpp",
    "r.timeout(std::chrono::seconds(seconds));",
    "r.timeout(asp::Duration::fromSecs(seconds));")
replace_once("src/core/Updater.cpp",
    "    auto pkg = Mod::get()->getPackagePath();",
    "    auto pkg = std::filesystem::path(Mod::get()->getPackagePath().string());")
replace_once("src/core/Updater.cpp",
    "geode::utils::string::pathToString(fresh.filename())",
    "fresh.filename().string()")
replace_once("src/core/Updater.cpp", "cfg().updateNotify",
    'Mod::get()->getSettingValue<bool>("update-notify")')
replace_once("src/core/Updater.cpp", "cfg().autoUpdate",
    'Mod::get()->getSettingValue<bool>("auto-update")')

# Restore updater controls as native Geode mod settings.
manifest_path = root / "mod.json"
manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
settings = manifest.setdefault("settings", {})
settings.setdefault("auto-update", {
    "type": "bool",
    "name": "Automatic Updates",
    "default": False,
    "description": "Automatically check for xyzBot updates when the game starts."
})
settings.setdefault("update-notify", {
    "type": "bool",
    "name": "Update Notifications",
    "default": True,
    "description": "Show a notification when an xyzBot update is available."
})
manifest_path.write_text(json.dumps(manifest, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
print("Applied GD 2.2091 PlayLayer hooks and Geode 6.1.0 updater API/settings compatibility fixes.")
