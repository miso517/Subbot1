# Third-party notices

## Click Between Frames

Selected input-timing and player-substep design concepts in Subbot1 are adapted from:

- Project: https://github.com/theyareonit/Click-Between-Frames
- Copyright: Copyright (c) 2025 theyareonit
- License: MIT License

MIT License

Copyright (c) 2025 theyareonit

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.


## Silicate trajectory and physics simulator

The trajectory path data structures, point-thinning/merging helpers, draw-node renderer, fake-player prediction flow, selected physics/collision helpers, and visit-driven hitbox overlay in `src/trajectory/` are adapted from the GPL-3.0-licensed Silicate upstream project:

- Project: https://git.puppy.lgbt/silicate/silicate-upstream
- Source references: Silicate `src/trajectory/path.hpp`, `src/trajectory/path.cpp`, `src/trajectory/renderer.hpp`, `src/trajectory/renderer.cpp`, `src/trajectory/trajectory.hpp`, `src/trajectory/trajectory.cpp`, `src/physics/collisions.hpp`, `src/physics/collisions.cpp`, `src/physics/player.hpp`, `src/physics/player.cpp`, `src/physics/gravity.hpp`, `src/physics/gravity.cpp`, `src/assist/hitboxes.hpp`, and `src/assist/hitboxes.cpp`. The Android/Geode hitbox adaptation is in Subbot1 `src/trajectory/Hitboxes.hpp` and `src/trajectory/Hitboxes.cpp`.
- License: GNU General Public License v3.0
- Adaptations: namespaced for Subbot1, converted to Geode 6.1 / Geometry Dash 2.2091 bindings, separated simulation-only state from live game state, connected to hidden PlayerObject clones, and made compatible with the Android Cocos renderer.
- Scope note: the port mirrors Silicate's implemented simulation/collision paths; Silicate's upstream has incomplete collision/trigger coverage, and Subbot1 does not claim support for every GD trigger or third-party physics modification.

Silicate's UI is built on Tabby/ImGui with a Win32 window hook. That backend cannot be compiled unchanged for Android, so Subbot1 uses a native Cocos/Geode UI that follows Silicate's section-card, translucent surface, rounded-corner, border, spacing, and navigation design rather than importing the Windows UI backend.


## Dear ImGui control surface

The in-game interface uses:

- Dear ImGui: https://github.com/ocornut/imgui — MIT License.
- gd-imgui-cocos: https://github.com/matcool/gd-imgui-cocos — MIT License.
- Android touch compatibility patch in `patches/imgui-cocos-phone-touch-g6.patch`: based on the Geode 6 phone-touch fix used by GucciBot (GPL-3.0), adapted for Subbot1 and applied to the pinned gd-imgui-cocos revision. The patch prevents Geode 6.1.0's non-zero synthetic mouse position from suppressing touch coordinates.


## Android ImGui frame scaling

The mobile coordinate-space adaptation in `patches/imgui-cocos-frame-scale-g6.patch` is based on the GPL-3.0-licensed Geode 6 frame-scaling patch used by GucciBot, adapted for Subbot1's Android build. It scales ImGui display coordinates, rendered output, and touch coordinates together.
