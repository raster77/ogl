#include "gl2d/Gl2d.hpp"
#include <glad/gl.h>
#include <cstdio>
#include <cstdlib>
#include <memory>

static int failures = 0;

static void readPixel(int screenX, int screenY, int windowHeight, unsigned char (&out)[4]) {
	glReadPixels(screenX, windowHeight - 1 - screenY, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, out);
}

static void expectAtLeast(const char* what, unsigned char actual, unsigned char minimum) {
	bool ok = actual >= minimum;
	std::printf("  %-60s %3d  (expected >= %3d)  %s\n", what, actual, minimum, ok ? "OK" : "FAIL");
	if (!ok) ++failures;
}

static void expectNear(const char* what, unsigned char actual, unsigned char expected, int tolerance) {
	bool ok = std::abs(static_cast<int>(actual) - static_cast<int>(expected)) <= tolerance;
	std::printf("  %-60s %3d  (expected ~%3d +/- %d)  %s\n", what, actual, expected, tolerance,
			ok ? "OK" : "FAIL");
	if (!ok) ++failures;
}

int main() {
	gl2d::RenderWindow window(gl2d::WindowProps("BloomEffectGlow", 200, 200));

	if (!window.getNativeWindow()) {
		std::printf("SKIP: no OpenGL context available\n");
		return 77;
	}

	gl2d::PostProcessChain chain(window, 200, 200);
	auto fxBloom = std::make_shared<gl2d::BloomEffect>();
	chain.addEffect(fxBloom);

	/* A bright (but not fully saturated -- 200/255, so a stronger glow can still push it brighter)
	 * red square well clear of the window edges, on a background dark enough (10/255 = 0.039
	 * brightness) to sit well under BloomEffect's default threshold (0.35). */
	gl2d::RectangleShape square(gl2d::Vec2(40.0f, 40.0f));
	square.setPosition(gl2d::Vec2(80.0f, 80.0f));
	square.setColor(gl2d::Color(200, 50, 50));

	chain.clear(gl2d::Color(10, 10, 10));
	window.draw(square);
	chain.display();
	glFinish();

	unsigned char center[4];
	unsigned char justOutside[4];
	unsigned char far[4];
	readPixel(100, 100, 200, center);       /* deep inside the square */
	readPixel(70, 100, 200, justOutside);   /* 10 texels left of the square's edge, within blur reach */
	readPixel(10, 10, 200, far);            /* far corner, well outside the blur's ~24-texel reach */

	expectAtLeast("bright square stays at least as bright (additive composite)", center[0], 195);
	expectAtLeast("just outside the square, the glow visibly bleeds onto the background", justOutside[0], 40);
	/* Background far from the square: the bright-pass rejects it outright (brightness 0.039 is well
	 * under the 0.35 threshold), so the blur has nothing to spread there and this pixel should read
	 * as the untouched scene color -- catches a bright-pass threshold that isn't actually filtering. */
	expectNear("far from the square, the background is untouched by the glow", far[0], 10, 10);

	std::printf("\n%s\n", failures == 0 ? "ALL PASS" : "TESTS FAILED");
	return failures == 0 ? 0 : 1;
}
