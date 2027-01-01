# Subbot1

An Android Geometry Dash macro bot and precision-physics toolkit for **Geometry Dash 2.2091** on **Geode 6.1.0**.

## Features

- **Macro record and playback** – records press/release events for both players and replays them at their recorded physics-tick positions.
- **Integrated CBF timing** – native timestamped touch inputs and bot inputs share one queue, so separate input hooks do not compete for timing.
- **Sub-FPS physics splitting** – splits player updates inside a 240 Hz physics tick. The numeric setting accepts a non-zero unsigned 64-bit value (1 through 18446744073709551615).
- **True substep stepper** – advance one configured subdivision, one 240 Hz physics tick, or one rendered frame.
- **Checkpoint backstep** – restore a previous native 2.2091 checkpoint, including the game-state data saved by Geometry Dash. The in-memory history is bounded to 120 snapshots for mobile memory safety.
- **SLC3 replay export** – writes standard Silicate `.slc` V3 action atoms so other SLC3-compatible bots can read the macro. Recording stop auto-saves to the mod save folder; the panel also has a Save .SLC control.
- **Trajectory display** – cyan recent-position trail plus an amber short-horizon kinematic estimate.
- **Adaptive touch UI** – dark grouped controls with layout and button sizing adjusted for narrow and landscape Android screens. Substep, frame, backstep, and stepper toggle controls remain on the in-level HUD.

## Important runtime limits

The maximum accepted Sub-FPS value is a configuration limit, **not** a promise that the phone will execute that many physics updates. Actual subdivisions are capped at **32 per 240 Hz game tick** to keep accidental huge values from freezing the game. The UI reports when the requested rate is capped.

The stepper's `STEP SUB` advances one subdivision of the current 240 Hz physics tick. `STEP TICK` advances all configured subdivisions for one 240 Hz tick, while `STEP FRAME` advances one rendered update. Backstep restores a real `CheckpointObject` created by Geometry Dash; history is limited to the most recent 120 saved states, and a state is only added when the stepper is enabled. A checkpoint may not reproduce every external mod's private state.

The amber trajectory remains a local kinematic estimate based on recent player motion. It is not yet Silicate's full collision-, trigger-, and game-mode-aware forward simulator; it does not guarantee a safe path. The cyan trail remains visible while the stepper is paused.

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

Subbot1 is licensed under the MIT License; see [LICENSE](LICENSE).

The input-timing and substep-queue design is adapted from the MIT-licensed [Click Between Frames](https://github.com/theyareonit/Click-Between-Frames) project by theyareonit. Attribution and license text are included in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

The xdBot interface and Silicate's panel organization were used as design references only; their UI source is not copied. Silicate upstream and Felinium are GPL-3.0, while this project remains MIT. Their physics/trajectory code is therefore not copied into this repository. The current amber prediction is an independent kinematic estimate, not a full Silicate trajectory port.
