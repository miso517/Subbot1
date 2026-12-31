# Subbot1

A Geometry Dash botting and frame-analysis mod targeting **Geometry Dash 2.2091 on Android** and **Geode 6.1.0**.

> **Development status:** early scaffold. The repository is not yet a working level bot. The first implementation establishes the Geode project, checked integer/timeline primitives, and CI build checks. Game-layer input injection, deterministic replay, collision-aware trajectory prediction, and the finished in-game panel are still in progress.

## Platform

- Android 64-bit only (Android64).
- Windows, macOS, and iOS are not build targets for this project.

## Planned features

- Record and replay player inputs on a frame/substep timeline.
- Integrate Click Between Frames (CBF) timing into one bot-owned physics-step pipeline.
- Store the requested sub-FPS as an unsigned 64-bit integer (zero is invalid; maximum 18446744073709551615).
- Provide a frame and substep stepper with safe overflow/underflow handling.
- Draw predicted trajectories and distinguish predictions from confirmed collision results.
- Build a compact, touch-friendly panel inspired by the workflow of existing bot tools, with an independently implemented UI.

## Important sub-FPS limit

The full uint64_t range is supported as a **configuration value**. It is not a promise that the game can execute that many physics steps per rendered frame. Runtime work must have a separate, explicit step budget so a very large value cannot freeze the game or overflow memory. The scheduler reports when the runtime budget caps a requested rate.

## Build

Use the Geode SDK for Geometry Dash 2.2091 with GEODE_SDK configured, then build with CMake. The checked-in GitHub Actions workflow builds Android64 and runs the standalone core tests.

## Source research and reuse

- [Geode documentation](https://github.com/geode-sdk/docs) and the [official example mod](https://github.com/geode-sdk/example-mod) are the source of the project/build conventions.
- [xdBot](https://github.com/slideglide/xdBot) is a UI/workflow reference. No license file was found during research, so its source is **not copied**; Subbot1's UI will be independently implemented.
- [Click-Between-Frames](https://github.com/theyareonit/Click-Between-Frames) is an MIT-licensed CBF architecture reference. Its old game-version/platform-specific hooks and binary patches are not copied wholesale. The implementation will integrate timing with Subbot1's own bot pipeline instead of stacking incompatible independent hooks.
- Other bot projects are treated as behavioral/architecture references unless a reusable source file's license is verified.

## Safety and correctness principles

- Keep requested numeric precision separate from the amount of work performed in a live frame.
- Use checked arithmetic for frame/substep coordinates.
- Keep bot input scheduling, CBF timing, and physics stepping under one owner to avoid duplicate hooks and order-dependent behavior.
- Do not label an approximate path as collision-accurate. Portals, pads, orbs, slopes, collisions, speed changes, and player-specific physics must be incorporated before trajectory predictions can be considered authoritative.

## License

MIT. See [LICENSE](LICENSE).
