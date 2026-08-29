#include "gl2d/Gl2d.hpp"
#include <glad/gl.h>
#include <cstdio>
#include <cstdlib>
#include <memory>

static int failures = 0;

static void readPixel(int screenX, int screenY, int windowHeight, unsigned char (&out)[4]) {
	glReadPixels(screenX, windowHeight - 1 - screenY, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, out);
}

static void expectNear(const char* what, unsigned char actual, unsigned char expected, int tolerance) {
	bool ok = std::abs(static_cast<int>(actual) - static_cast<int>(expected)) <= tolerance;
	std::printf("  %-60s %3d  (expected ~%3d +/- %d)  %s\n", what, actual, expected, tolerance,
			ok ? "OK" : "FAIL");
	if (!ok) ++failures;
}

static void expectBetween(const char* what, unsigned char actual, unsigned char low, unsigned char high) {
	bool ok = actual > low && actual < high;
	std::printf("  %-60s %3d  (expected strictly between %3d and %3d)  %s\n", what, actual, low, high,
			ok ? "OK" : "FAIL");
	if (!ok) ++failures;
}

int main() {
	gl2d::RenderWindow window(gl2d::WindowProps("BlurEffectSoftening", 200, 200));

	if (!window.getNativeWindow()) {
		std::printf("SKIP: no OpenGL context available\n");
		return 77;
	}

	gl2d::PostProcessChain chain(window, 200, 200);
	auto fxBlur = std::make_shared<gl2d::BlurEffect>();
	chain.addEffect(fxBlur);

	/* A hard-edged bright square on a dark background: (60,60)-(140,140) in a 200x200 window, so its
	 * left edge sits at x=60, well clear of the blur's ~24-texel reach (17 taps * 3 texels radius on
	 * either side) from the window border. */
	gl2d::RectangleShape square(gl2d::Vec2(80.0f, 80.0f));
	square.setPosition(gl2d::Vec2(60.0f, 60.0f));
	square.setColor(gl2d::Color(230, 230, 230));

	chain.clear(gl2d::Color(20, 20, 20));
	window.draw(square);
	chain.display();
	glFinish();

	unsigned char center[4];
	unsigned char farBackground[4];
	unsigned char leftEdge[4];
	unsigned char topEdge[4];
	readPixel(100, 100, 200, center);          /* deep inside the square */
	readPixel(10, 10, 200, farBackground);     /* far corner, well outside the square and its blur reach */
	readPixel(60, 100, 200, leftEdge);         /* on the square's original hard left edge (vertical line) */
	readPixel(100, 60, 200, topEdge);          /* on the square's original hard top edge (horizontal line) */

	expectNear("center of the square stays bright", center[0], 230, 20);
	expectNear("background far from the square stays dark", farBackground[0], 20, 15);
	/* The left edge is a vertical line, so only a horizontal tap offset (the first pass) can soften
	 * it; the top edge is a horizontal line, so only a vertical tap offset (the second pass) can
	 * soften it. Neither reads as the sharp foreground nor the sharp background value only if both
	 * passes actually ran -- a bug that skipped the vertical pass (e.g. writing straight into
	 * destination instead of the intermediate target) would leave topEdge at the original hard value
	 * while still passing the leftEdge check alone. */
	expectBetween("original hard left edge is now a gradient (horizontal pass ran)", leftEdge[0], 40, 210);
	expectBetween("original hard top edge is now a gradient (vertical pass ran)", topEdge[0], 40, 210);

	std::printf("\n%s\n", failures == 0 ? "ALL PASS" : "TESTS FAILED");
	return failures == 0 ? 0 : 1;
}
