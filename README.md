# gl2d

A minimal 2D OpenGL rendering pipeline written in C++23, with an API deliberately modeled
after SFML's graphics module (`RenderWindow` / `Drawable` / `Transformable` / shape classes).
`engine/` is the library; `examples/` holds a set of small demo executables that exercise it, from the baseline `sandbox` to focused programs for the newer surfaces (an HTML5-`Canvas`-style drawing API, nine-patch panels, tweening/easing, and the glow/shadow post effects -- see the Examples table).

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
  (`ShaderEffect` for one-shader passes, plus multi-pass effects like `BlurEffect`, `BloomEffect`,
  `GlowEffect` and `DropShadowEffect`) on top of a `RenderTexture`-backed scene target.
- **Sprite sheets and animation** — `SpriteSheet` (uniform grid or named regions) and
  `AnimatedSprite` (time-driven frame playback over a sheet).
- **Nine-patch panels** — `NinePatchSprite` resizes a border/frame texture by slicing it into a
  3×3 grid (corners fixed, edges stretch), so panels and sprites stay crisp instead of being
  uniformly stretched like `Sprite`.
- **HTML5-`Canvas` API** — an immediate-mode drawing surface bound to a `RenderWindow`: fills and
  strokes (rects, rounded rects, arcs, quadratic/bezier curves) with ear-clipping triangulation,
  a save/restore transform-and-style stack, `drawImage`, `fillText`, gradients and patterns, plus
  raw pixel access via `ImageData`; `Path2D` is a reusable standalone path, `CanvasGradient`/
  `CanvasPattern`/`ImageData` are the supporting types. Each gap vs. a browser canvas is a
  deliberate, documented choice keeping the implementation on primitives the engine already has.
- **Time and tweens** — `Clock`/`Time` (SFML's stopwatch/interval, `steady_clock`-backed, no GLFW
  dependency), and `Tween<T>` + `Easing` (Penner curves) to drive animation by hand; `Transform`
  builds raw translate/rotate/scale for vertex data built outside the shape hierarchy.
- **Dear ImGui integration** — `ImGuiLayer` bridges Dear ImGui's GLFW + OpenGL3 backends onto a `RenderWindow`, for debug/tooling UI (set panels, profiling, effect editors) that coexists with the gl2d pipeline. It is constructed *after* the window so its GLFW callbacks chain onto the ones `RenderWindow::create` installed, and declared after it so it is destroyed *before* it (the ImGui backends need a live GL context to shut down). Its header includes no ImGui header, so a target that never calls `ImGui::*` pays nothing to compile; `render()` calls `setRenderTarget()` before the ImGui draw-data pass, so the scene reaches the screen before the UI draws on top of it. ImGui has one global context, so only one `ImGuiLayer` may exist at a time. See `examples/imgui` (the bridge on its own) and `examples/imguiglow` (an ImGui panel editing a `GlowEffect` scene).
- **Gamepad input** — `Gamepad` real-time button/axis queries built on GLFW's standardized
  (SDL `gamecontrollerdb`) mapping, so `Button::A`/`Axis::LeftX` mean the same physical control
  regardless of device, plus `Event::GamepadConnected`/`GamepadDisconnected` broadcast to every
  open `RenderWindow`.
- **Views/cameras**, **per-shape/per-primitive AABB culling**, custom shaders via
  `RenderStates`, real-time keyboard/mouse input alongside an SFML-3-style
  `pollEvent()` event queue.

See `CLAUDE.md` for a detailed architecture and conventions guide.

## Requirements

- CMake 3.16+
- A C++23 compiler (the engine and examples build warning-free under
  `-Wall -Wextra -Werror=switch -Werror=reorder` / MSVC `/W4`)
- An OpenGL 3.3 core-capable driver

All other dependencies (GLFW, glad generated for OpenGL 3.3 core, stb, Dear ImGui) are vendored
under `libs/` and built via `add_subdirectory` — no system install step is needed. `nlohmann/json`
is also vendored there, used by a couple of examples (not the engine itself).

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
| `canvas` | Immediate-mode drawing on a `Canvas` -- a paint app whose strokes persist across frames. |
| `canvasshapes` | `Canvas` fills, strokes, gradients, patterns, `drawImage` and `fillText`. |
| `canvasfillrules` | Fill-rule behavior of the ear-clipping-with-holes triangulator (self-intersecting rings, holes, windings). |
| `canvaspixels` | `ImageData` raw RGBA pixel access: `createImageData`/`getImageData`/`putImageData`. |
| `canvasshadowclip` | `Canvas` shadow properties and stencil clipping, including how shadows are approximated here. |
| `canvasui` | A small UI toolkit built on `Canvas`: hit-testing, styling and a reused `Path2D`. |
| `beziereditor` | Interactive cubic Bezier editor -- drag control points, tune the stroke from an ImGui panel. |
| `ninepatch` | `NinePatchSprite` vs. a uniformly-scaled `Sprite`, showing corners and edges staying crisp. |
| `tweens` | `Tween<T>` + `Easing` driving `Transformable` setters (one square per curve) and `Color` tweening. |
| `glow` | `GlowEffect` run directly against a transparent target. |
| `dropshadow` | `DropShadowEffect` run directly against a transparent target. |
| `geomap` | Natural-Earth GeoJSON map (land, borders, lakes, rivers) panned/zoomed via a `View`. |
| `walkers` | Genetic-algorithm walking creatures, with a live population/fitness overlay. |
| `imgui` | `ImGuiLayer` bridging Dear ImGui onto a `RenderWindow`, driving a scene with an ImGui control panel. |
| `imguiglow` | An ImGui panel editing a `GlowEffect` scene live. |
| `gamepad` | `Gamepad` real-time state and `Event::GamepadConnected`/`GamepadDisconnected`: a button grid, two stick visualizers and two trigger bars, plus a "last input" readout that names whichever button or axis was just pressed/moved. |
| `audio` | `engine-audio` exercised side by side with `engine`: a playback-device dropdown (`AudioEngine::getAvailableDevices()`) that tears down and reopens every `Sound`/`Music` on selection, four formats decoded through `SoundBuffer`/`Sound` (WAV/OGG/MP3/FLAC) replayed on click, and a longer track streamed through `Music` with play/pause/stop/loop and a progress bar. |

## Tests

`tests/` contains standalone regression programs (not yet wired into CTest) written
alongside specific engine changes — see `tests/README.md` for how to run them and what each
one covers.

## Project layout

```
engine/       the gl2d library (include/gl2d public headers, src/ implementation)
examples/     one demo executable per subdirectory (see table above)
tests/        standalone regression programs, run manually (see tests/README.md)
libs/         vendored dependencies (glfw, glad, stb, imgui, nlohmann/json) — do not edit
assets/       fonts/images/textures used by the examples and tests
docs/         Doxygen output/config
```
