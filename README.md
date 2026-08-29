# gl2d

A minimal 2D OpenGL rendering pipeline written in C++23, with an API deliberately modeled
after SFML's graphics module (`RenderWindow` / `Drawable` / `Transformable` / shape classes).
`engine/` is the library; `examples/` holds a set of small demo executables that exercise it.

## Features

- **SFML-shaped API** — `RenderWindow::clear()` → any number of `draw(drawable, states)` →
  `display()`, with `RectangleShape`, `Sprite`, `CircleShape`, `ConvexShape`, `Text`/`SdfText`
  all deriving from `Drawable` + `Transformable` (position/rotation/scale/origin,
  cached transform matrix).
- **Batched quad rendering** — up to `maxQuads` (10000 by default) rectangles/sprites/glyphs
  batch into one draw call, with up to 8 bound texture slots per batch, auto-flushing when a
  batch fills up or its shader/blend mode/texture set changes.
- **Circles and arbitrary convex polygons** — `CircleShape` (immediate triangle fan) and
  `ConvexShape` (caller-defined point list), both with optional mitred outlines.
- **Text** — bitmap (`Font`/`Text`, via `stb_truetype` baking) and signed-distance-field
  (`SdfFont`/`SdfText`) rendering, the latter staying crisp at any scale and still batching
  into a single draw call. Both support UTF-8.
- **Post-processing** — `PostProcessChain` composes full-screen shader passes
  (`ShaderEffect` for one-shader passes, plus multi-pass effects like `BlurEffect` and
  `BloomEffect`) on top of a `RenderTexture`-backed scene target.
- **Sprite sheets and animation** — `SpriteSheet` (uniform grid or named regions) and
  `AnimatedSprite` (time-driven frame playback over a sheet).
- **Views/cameras**, **per-shape/per-primitive AABB culling**, custom shaders via
  `RenderStates`, and real-time keyboard/mouse input alongside an SFML-3-style
  `pollEvent()` event queue.

See `CLAUDE.md` for a detailed architecture and conventions guide.

## Requirements

- CMake 3.16+
- A C++23 compiler (the engine and examples build warning-free under
  `-Wall -Wextra -Werror=switch -Werror=reorder` / MSVC `/W4`)
- An OpenGL 3.3 core-capable driver

All other dependencies (GLFW, glad generated for OpenGL 3.3 core, stb) are vendored under
`libs/` and built via `add_subdirectory` — no system install step is needed.

## Build

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build -j"$(nproc)"
./build/examples/sandbox/sandbox
```

## Examples

Each subdirectory under `examples/` is its own executable (built as part of the default
build):

| Example | What it shows |
|---|---|
| `sandbox` | Baseline scratch example for exercising the engine. |
| `shapes` | Every drawable shape with outlines: `RectangleShape`, `CircleShape`, `ConvexShape`. |
| `primitives` | `PrimitiveArray` across all six primitive types (points, lines, triangles, fans, strips). |
| `spritesheet` | `SpriteSheet` (grid + named regions) and `AnimatedSprite` playback. |
| `sdftext` | `SdfFont`/`SdfText` compared side by side against bitmap `Font`/`Text`. |
| `particles` | A gravity-affected, alpha-faded particle fountain with alpha blending. |
| `rendertexture` | Off-screen rendering into a `RenderTexture`, sampled both as a post-processed full-screen pass and as a small unprocessed thumbnail. |
| `postprocess` | `PostProcessChain` with several toggleable full-screen passes (grayscale, vignette, chromatic aberration, bloom, pixelation, color grading, ...). |
| `galaxies` | Simplified elliptical/spiral galaxy formation, driven purely by procedural star kinematics. |
| `droneswarm` | 5000-drone formation animation rendered through a bloom post-process chain. |
| `stresstest` | Batching/flush behavior under a large shape count. |

## Tests

`tests/` contains standalone regression programs (not yet wired into CTest) written
alongside specific engine changes — see `tests/README.md` for how to run them and what each
one covers.

## Project layout

```
engine/       the gl2d library (include/gl2d public headers, src/ implementation)
examples/     one demo executable per subdirectory (see table above)
tests/        standalone regression programs, run manually (see tests/README.md)
libs/         vendored dependencies (glfw, glad, stb) — do not edit
assets/       fonts/images/textures used by the examples and tests
docs/         Doxygen output/config
```
