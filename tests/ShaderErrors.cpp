#include "gl2d/Gl2d.hpp"
#include <cstdio>
int main() {
	gl2d::RenderWindow window(gl2d::WindowProps("ShaderErrors", 100, 100));

	/* Window creation fails with no display (headless CI, no X server). The library degrades
	 * correctly -- every draw call becomes a no-op -- but the raw GL calls below would run through
	 * function pointers glad never got to load. 77 is CTest's conventional "skipped" code. */
	if (!window.getNativeWindow()) {
		std::printf("SKIP: no OpenGL context available\n");
		return 77;
	}
	gl2d::Shader broken("#version 330 core\nvoid main() { this is not glsl }", "#version 330 core\nvoid main() {}");
	std::printf("%s\n", !broken.isValid() ? "PASS: invalid shader reported and left unusable" : "FAIL");
	return broken.isValid() ? 1 : 0;
}
