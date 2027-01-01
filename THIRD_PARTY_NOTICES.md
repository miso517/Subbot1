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


## Silicate trajectory renderer

The trajectory path data structures, point-thinning/merging helpers, and draw-node renderer in `src/trajectory/` are adapted from the GPL-3.0-licensed Silicate upstream project:

- Project: https://git.puppy.lgbt/silicate/silicate-upstream
- Source: `src/trajectory/path.hpp`, `src/trajectory/path.cpp`, `src/trajectory/renderer.hpp`, and `src/trajectory/renderer.cpp`
- License: GNU General Public License v3.0
- Adaptations: namespaced for Subbot1, made safe for Geode Android, and connected to the mobile Cocos renderer.

Silicate's UI is built on Tabby/ImGui with a Win32 window hook. That backend cannot be compiled unchanged for Android, so Subbot1 uses a native Cocos/Geode UI that follows Silicate's section-card, translucent surface, rounded-corner, border, spacing, and navigation design rather than importing the Windows UI backend.
