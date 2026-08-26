#include "gl2d/Gl2d.hpp"
#include <glad/gl.h>
#include <cstdio>

static int fails = 0;
static void check(const char* what, bool ok) {
	std::printf("  %-52s %s\n", what, ok ? "OK" : "FAIL");
	if (!ok) ++fails;
}

int main() {
	gl2d::RenderWindow window(gl2d::WindowProps("DefaultView", 200, 200));

	/* Window creation fails with no display (headless CI, no X server). The library degrades
	 * correctly -- every draw call becomes a no-op -- but the raw GL calls below would run through
	 * function pointers glad never got to load. 77 is CTest's conventional "skipped" code. */
	if (!window.getNativeWindow()) {
		std::printf("SKIP: no OpenGL context available\n");
		return 77;
	}

	const gl2d::View& def = window.getDefaultView();
	check("default view is sized to the window",
			def.getSize().x == 200.0f && def.getSize().y == 200.0f);
	check("its top-left corner is (0, 0)",
			def.getCenter().x == 100.0f && def.getCenter().y == 100.0f);
	check("active view starts out as the default view",
			window.getView().getCenter().x == def.getCenter().x
			&& window.getView().getSize().x == def.getSize().x);

	/* A zoomed camera, then back to screen coordinates through getDefaultView(). */
	window.setView(gl2d::View(gl2d::Vec2(1000.0f, 1000.0f), gl2d::Vec2(50.0f, 50.0f)));
	check("setView does change the active view", window.getView().getSize().x == 50.0f);
	check("default view is untouched by setView", window.getDefaultView().getSize().x == 200.0f);

	window.setView(window.getDefaultView());
	check("getDefaultView restores screen coordinates",
			window.getView().getSize().x == 200.0f && window.getView().getCenter().x == 100.0f);

	/* And rendering follows: a quad at (0, 0) must show up top-left again. */
	window.clear(gl2d::Color(0, 0, 0));
	gl2d::RectangleShape r(gl2d::Vec2(40.0f, 40.0f));
	r.setColor(gl2d::Color::RED);
	window.draw(r);
	window.setView(window.getView());
	glFinish();
	unsigned char p[4] = {0, 0, 0, 0};
	glReadPixels(20, 180, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, p);
	check("renders correctly once back on the default view", p[0] > 200 && p[1] < 50);

	std::printf("\n%s\n", fails == 0 ? "ALL PASS" : "TESTS FAILED");
	return fails == 0 ? 0 : 1;
}
