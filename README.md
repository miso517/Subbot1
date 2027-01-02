# xyzBot x Silicate — isolated Android build

This branch builds the source package supplied for this task, without replacing Subbot1's default branch or changing the existing Subbot1 pull request.

The source package is stored as ordered Base64 parts under `source/parts/`. The GitHub Actions workflow reconstructs the package into `build-source/` and builds it for Android64 through the official Geode build action.

## Target

- Geometry Dash Android: 2.2091
- Geode SDK: 6.1.0
- Mod ID: `peonyport.xyzsil` (kept distinct from `miso517.subbot1` to avoid an installation identity collision)
- Output artifact: `xyzbot-silicate-Android64`

## Source integrity

The original uploaded ZIP in the Library was not modified. This branch contains the corrected build copy. The compile fixes are recorded in `BUILD_PATCH_NOTES.md`.
