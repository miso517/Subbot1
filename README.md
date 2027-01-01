# Subbot1

An Android Geometry Dash macro bot and precision-physics toolkit for **Geometry Dash 2.2091** on **Geode 6.1.0**.

## Features

- **Macro record and playback** – records press/release events for both players and replays them at their recorded physics-tick positions.
- **Integrated CBF timing** – native timestamped touch inputs and bot inputs share one queue, so separate input hooks do not compete for timing.
- **64-bit Sub-FPS stepper** – accepts every non-zero unsigned 64-bit setting (1 through 18446744073709551615) and advances one subdivision on demand. The configured count is never expanded into a large per-click loop or queue.
- **True substep stepper** – advance one configured subdivision, one 240 Hz physics tick, or one rendered frame.
- **Checkpoint backstep** – restore a previous native 2.2091 checkpoint, including the game-state data saved by Geometry Dash. The in-memory history is bounded to 120 snapshots for mobile memory safety.
- **SLC3 replay export** – writes standard Silicate `.slc` V3 action atoms so other SLC3-compatible bots can read the macro. Recording stop auto-saves to the mod save folder; the panel also has a Save .SLC control.
- **Mobile trajectory renderer** – Silicate-derived path and outline renderer, with configurable prediction length/width and optional cyan trail. The prediction itself is currently kinematic, not collision-simulated.
- **Adaptive touch UI** – dark translucent rounded glass controls with layout and button sizing adjusted for narrow and landscape Android screens. Substep, frame, backstep, and stepper toggle controls remain on the in-level HUD.

## Important runtime limits

The stored Sub-FPS value is not clamped to 32 or 4096: the full unsigned 64-bit range is accepted. `STEP SUB` executes only the next subdivision per button press; the runtime does not eagerly loop through or allocate the entire requested subdivision count. This avoids a huge request freezing the phone. At extreme rates, Geometry Dash's own single-precision player positions and timers become the practical precision limit, so accepting a 64-bit value does not guarantee a visibly distinct movement on every subdivision.

The stepper's `STEP SUB` advances one subdivision of the current 240 Hz physics tick. `STEP TICK` advances one full 240 Hz physics tick, while `STEP FRAME` advances one rendered update. Backstep restores a real `CheckpointObject` created by Geometry Dash; history is limited to the most recent 120 saved states, and a state is only added when the stepper is enabled. A checkpoint may not reproduce every external mod's private state.

The amber trajectory remains a local kinematic estimate based on recent player motion. It is not yet Silicate's full collision-, trigger-, and game-mode-aware forward simulator; it does not guarantee a safe path. The cyan trail remains visible while the stepper is paused. While paused, Subbot1 captures Geometry Dash's queued touch-button commands before the paused scheduler would clear them, then dispatches one DOWN/UP edge through GD's normal `GJBaseGameLayer::handleButton` path before each manual advance. This is intended to make a tap followed by `STEP SUB` or `STEP FRAME` behave like Echo's stepper; it still requires in-game confirmation on Android.

## Install and build

This repository targets Android64 only:

- Geometry Dash: **2.2091**
- Geode: **6.1.0**
- Mod ID: `miso517.subbot1`

Build with the Geode Android64 SDK workflow in GitHub Actions. The workflow runs core tests and builds the Android mod package; successful builds upload a `.geode` artifact named `Subbot1-Android64`.

## Replay format

The exporter writes the SLC3 container header, 64-byte metadata block, and standard ActionAtom input sections from the public SLC V3 format. The writer emits jump/left/right press and release actions with substep timing mapped into the replay's TPS. This is compatible with software that supports SLC V3 built-in action atoms; V2-only readers are not compatible. Exported files are named `Subbot1.slc` in the Geode mod save folder.

## Compatibility

Subbot1 contains its own CBF timing pipeline. Do not run another CBF implementation at the same time. The mod manifest declares incompatibilities with `syzzi.click_between_frames` and `zmx.cbf-lite`.

This mod changes gameplay timing and is intended for practice, testing, and offline botting. It is not a claim of leaderboard- or record-eligible gameplay.

## Credits and licenses

Subbot1 is distributed under the GNU General Public License v3.0; see [LICENSE](LICENSE). The original CBF-derived portions retain their MIT attribution in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

The input-timing and substep-queue design is adapted from the MIT-licensed [Click Between Frames](https://github.com/theyareonit/Click-Between-Frames) project by theyareonit. Attribution and license text are included in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

Silicate's trajectory path/renderer module is adapted into Subbot1 under GPL-3.0. The fake-player physics simulator and collision/trigger hooks are not yet fully ported, so the amber prediction remains a local kinematic estimate and the projected player box is not a collision-derived death box. Silicate's Tabby/ImGui interface depends on a Win32 window hook; Android uses a native Cocos/Geode adaptation of its design instead of that Windows backend.
