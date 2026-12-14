# Vendored libraries

Folder names carry no version number, so updating a library does not touch any path. Update this table with every upgrade.

| Folder | Version | Version declared in | Upstream | Project files to keep on upgrade |
|---|---|---|---|---|
| `glfw` | 3.5.1 | `include/GLFW/glfw3.h` (`GLFW_VERSION_*`) | https://github.com/glfw/glfw | none |
| `imgui` | 1.93.1 (`master` branch) | `imgui.h` (`IMGUI_VERSION`) | https://github.com/ocornut/imgui | `CMakeLists.txt`, `Gl2dImConfig.hpp` |
| `miniaudio` | 0.11.26 | `miniaudio.h` (`MA_VERSION_*`) | https://github.com/mackron/miniaudio | `CMakeLists.txt` |
| `glad` | generator 2.0.8, OpenGL 3.3 core | header comment of `include/glad/gl.h` | https://gen.glad.sh | `CMakeLists.txt` |
| `stb` | image 2.32, image_write 1.18, truetype 1.28, vorbis 1.24 | first line of each file | https://github.com/nothings/stb | `CMakeLists.txt`, `StbImageImpl.c`, `StbTruetypeImpl.c` |

Before upgrading `miniaudio`, re-check the two workarounds described in `CLAUDE.md`.
