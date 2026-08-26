#include "gl2d/Gl2d.hpp"
#include <glad/gl.h>
#include <cstdio>

/* Draws WITHOUT ever calling clear(). Submitting the circle flushes the pending quad batch, and
 * setView() forces a final flush, so everything is in the back buffer before it is read back --
 * no display()/swap involved, which would leave the back buffer undefined. */
int main() {
	gl2d::RenderWindow window(gl2d::WindowProps("NoClearRendering", 200, 200));

	/* Window creation fails with no display (headless CI, no X server). The library degrades
	 * correctly -- every draw call becomes a no-op -- but the raw GL calls below would run through
	 * function pointers glad never got to load. 77 is CTest's conventional "skipped" code. */
	if (!window.getNativeWindow()) {
		std::printf("SKIP: no OpenGL context available\n");
		return 77;
	}

	gl2d::RectangleShape rect(gl2d::Vec2(200.0f, 200.0f));
	rect.setColor(gl2d::Color(255, 0, 0));

	gl2d::CircleShape circle(40.0f);
	circle.setPosition(gl2d::Vec2(20.0f, 20.0f));
	circle.setColor(gl2d::Color(0, 255, 0));

	window.draw(rect);
	window.draw(circle);
	window.setView(window.getView());
	glFinish();

	unsigned char quadPixel[4] = {0,0,0,0};
	unsigned char circlePixel[4] = {0,0,0,0};
	/* glReadPixels origin is bottom-left; the quad covers everything, the circle sits top-left. */
	glReadPixels(180, 10, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, quadPixel);
	glReadPixels(60, 140, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, circlePixel);

	std::printf("quad   = %3d %3d %3d  (expected 255 0 0)\n", quadPixel[0], quadPixel[1], quadPixel[2]);
	std::printf("circle = %3d %3d %3d  (expected 0 255 0)\n", circlePixel[0], circlePixel[1], circlePixel[2]);

	bool ok = quadPixel[0] > 200 && quadPixel[1] < 50 && circlePixel[1] > 200 && circlePixel[0] < 50;
	std::printf("%s\n", ok ? "PASS: renders correctly with no clear()" : "FAIL: nothing was rasterized");
	return ok ? 0 : 1;
}
