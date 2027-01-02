# Build compatibility fixes

Applied only to the copied build source; the original uploaded ZIP remains unchanged.

- Set the project language standard to C++23 for the Geode 6.1.0 toolchain.
- Updated the Backstep checkpoint snapshot container declarations to use the exact field types from the Geometry Dash 2.2091 bindings instead of removed legacy `gd::` aliases.
- Updated the Geode 2.2091 hook parameter types in Prof.cpp and Vis.cpp to the matching `std::vector` signatures.
- Converted Geode's save-directory string into `std::filesystem::path` explicitly in State.cpp and Render.cpp.
- Changed the manifest's Geode version from 6.2.0 to 6.1.0 while retaining the Geometry Dash 2.2091 target and original mod ID.
- Removed the one-byte invalid `resources/xyz-button.png` entry and its resource wildcard registration; retained the Arial font resource used by the UI.
- Updated stale README/about version references to Geometry Dash 2.2091 and Geode 6.1.0.
- This source package contains no tests directory, so this workflow runs the actual Android build rather than the unrelated Subbot1 unit-test target.

- Updated PlayLayer initialization hooks in Engine.cpp and Layout.cpp from the obsolete three-argument call to the two-argument signature exposed by Geode v6.1.0 / Geometry Dash 2.2091. The workflow applies this checked, single-match patch immediately after reconstructing the source package.

- Migrated Updater.cpp to the Geode 6.1.0 APIs: WebRequest timeout now uses asp::Duration::fromSecs, Mod::getPackagePath is converted from asp::fs::Path to std::filesystem::path for file operations, and the removed pathToString helper is replaced with std::filesystem path string conversion.
- Replaced references to removed Cfg::autoUpdate / Cfg::updateNotify fields with native Geode mod settings. Automatic update checks default to off; update notifications default to on.
