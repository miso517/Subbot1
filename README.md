# Subbot1

An Android Geometry Dash macro bot and precision-physics toolkit for **Geometry Dash 2.2091** on **Geode 6.1.0**.

## Features

- **Macro record and playback** – records press/release events for both players and replays them at their recorded physics-tick positions.
- **Integrated CBF timing** – native timestamped touch inputs and bot inputs share one queue, so separate input hooks do not compete for timing.
- **Sub-FPS physics splitting** – splits player updates inside a 240 Hz physics tick. The numeric setting accepts a non-zero unsigned 64-bit value (1 through 18446744073709551615).
- **Frame stepper** – pause/run, advance one rendered frame, or advance one 240 Hz physics tick.
- **Trajectory display** – cyan recent-position trail plus an amber short-horizon kinematic estimate.
- **Responsive touch UI** – controls are sized relative to the Android screen.

## Important runtime limits

The maximum accepted Sub-FPS value is a configuration limit, **not** a promise that the phone will execute that many physics updates. Actual subdivisions are capped at **32 per 240 Hz game tick** to keep accidental huge values from freezing the game. The UI reports when the requested rate is capped.

The stepper's `STEP TICK` advances one 240 Hz game physics tick; the configured Sub-FPS subdivisions for that tick execute together. `CURSOR ±TICK` and `CURSOR ±SUB` move a zero-based inspection cursor through physics ticks and subdivisions; they do not rewind or advance the simulation. A true one-substep-at-a-time simulation pause is not implemented yet. Rewinding safely requires complete snapshots of player, trigger, object, RNG, and level state.

The amber trajectory is a local kinematic estimate based on recent player motion. It does not simulate collisions, portals, moving objects, triggers, or game-mode changes and must not be treated as a guaranteed safe path.

## Install and build

This repository targets Android64 only:

- Geometry Dash: **2.2091**
- Geode: **6.1.0**
- Mod ID: `miso517.subbot1`

Build with the Geode Android64 SDK workflow in GitHub Actions. The workflow runs core tests and builds the Android mod package; successful builds upload a `.geode` artifact named `Subbot1-Android64`.

## Compatibility

Subbot1 contains its own CBF timing pipeline. Do not run another CBF implementation at the same time. The mod manifest declares incompatibilities with `syzzi.click_between_frames` and `zmx.cbf-lite`.

This mod changes gameplay timing and is intended for practice, testing, and offline botting. It is not a claim of leaderboard- or record-eligible gameplay.

## Credits and licenses

Subbot1 is licensed under the MIT License; see [LICENSE](LICENSE).

The input-timing and substep-queue design is adapted from the MIT-licensed [Click Between Frames](https://github.com/theyareonit/Click-Between-Frames) project by theyareonit. Attribution and license text are included in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

The xdBot interface was used as a design reference only; no xdBot source code is copied into this repository. Predictive-input source code licensed under GPL-3.0 was reviewed for concepts but is not incorporated into this MIT project.
