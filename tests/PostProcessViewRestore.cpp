#include "gl2d/Gl2d.hpp"
#include <glad/gl.h>
#include <cstdio>
#include <cstdlib>

static int failures = 0;

static void check(const char* what, bool ok) {
	std::printf("  %-52s %s\n", what, ok ? "OK" : "FAIL");
	if (!ok) ++failures;
}

static void expect(const char* what, int screenX, int screenY, int windowHeight, int r, int g, int b) {
	unsigned char p[4] = {0, 0, 0, 0};
	glReadPixels(screenX, windowHeight - 1 - screenY, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, p);
	bool ok = std::abs(p[0] - r) < 40 && std::abs(p[1] - g) < 40 && std::abs(p[2] - b) < 40;
	std::printf("  %-52s %3d %3d %3d  (expected %3d %3d %3d)  %s\n", what, p[0], p[1], p[2], r, g, b,
			ok ? "OK" : "FAIL");
	if (!ok) ++failures;
}

int main() {
	gl2d::RenderWindow window(gl2d::WindowProps("PostProcessViewRestore", 200, 200));

	if (!window.getNativeWindow()) {
		std::printf("SKIP: no OpenGL context available\n");
		return 77;
	}

	gl2d::PostProcessChain chain(window, 200, 200);

	/* A camera the caller had already set for on-screen rendering, before ever touching the chain. */
	gl2d::View userView(gl2d::Vec2(60.0f, 60.0f), gl2d::Vec2(120.0f, 120.0f));
	window.setView(userView);

	/* Zoomed exactly onto the square below: the whole output must be red if (and only if) the scene
	 * actually rendered through this view rather than the scene target's own default one. */
	chain.setView(gl2d::View(gl2d::Vec2(20.0f, 20.0f), gl2d::Vec2(40.0f, 40.0f)));

	gl2d::RectangleShape square(gl2d::Vec2(40.0f, 40.0f));
	square.setColor(gl2d::Color::RED);

	chain.clear(gl2d::Color::BLACK);
	window.draw(square);
	chain.display();
	glFinish();

	expect("scene rendered through chain.setView's camera", 100, 100, 200, 255, 0, 0);

	check("window's active view is restored after display()",
			window.getView().getCenter().x == userView.getCenter().x
			&& window.getView().getCenter().y == userView.getCenter().y
			&& window.getView().getSize().x == userView.getSize().x
			&& window.getView().getSize().y == userView.getSize().y);

	/* Overlay drawn straight to the window after the chain: setRenderTarget() (no clear) is what
	 * lets this land on top of the blit instead of needing another clear(). Switching to the default
	 * view first just keeps the overlay's screen position easy to reason about here -- unrelated to
	 * the restore behaviour already checked above. */
	window.setView(window.getDefaultView());
	gl2d::RectangleShape overlay(gl2d::Vec2(20.0f, 20.0f));
	overlay.setPosition(gl2d::Vec2(150.0f, 10.0f));
	overlay.setColor(gl2d::Color::GREEN);
	window.draw(overlay);
	window.setView(window.getView()); /* forces the flush */
	glFinish();

	expect("overlay drawn after chain.display() is visible", 160, 20, 200, 0, 255, 0);
	expect("blit content elsewhere survives the overlay draw", 20, 180, 200, 255, 0, 0);

	std::printf("\n%s\n", failures == 0 ? "ALL PASS" : "TESTS FAILED");
	return failures == 0 ? 0 : 1;
}
