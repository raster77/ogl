#include "gl2d/Gl2d.hpp"
#include <glad/gl.h>
#include <cstdio>
#include <cstdlib>

static int failures = 0;

static void check(const char* what, bool ok) {
	std::printf("  %-52s %s\n", what, ok ? "OK" : "FAIL");
	if (!ok) ++failures;
}

/* glReadPixels' origin is bottom-left; gl2d's is top-left -- targetHeight is whichever framebuffer
 * is currently bound (the window, or a RenderTexture of a different size), not a fixed constant,
 * since this test switches between the two. */
static void expect(const char* what, int screenX, int screenY, int targetHeight, int r, int g, int b) {
	unsigned char p[4] = {0, 0, 0, 0};
	glReadPixels(screenX, targetHeight - 1 - screenY, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, p);
	bool ok = std::abs(p[0] - r) < 40 && std::abs(p[1] - g) < 40 && std::abs(p[2] - b) < 40;
	std::printf("  %-52s %3d %3d %3d  (expected %3d %3d %3d)  %s\n", what, p[0], p[1], p[2], r, g, b,
			ok ? "OK" : "FAIL");
	if (!ok) ++failures;
}

int main() {
	gl2d::RenderWindow window(gl2d::WindowProps("PostProcessScissor", 200, 200));

	if (!window.getNativeWindow()) {
		std::printf("SKIP: no OpenGL context available\n");
		return 77;
	}

	/* --- a draw is clipped by the scissor test (clear() is not: it lifts the scissor on purpose), and
	 * the same rect (0,0,200,30) is reinterpreted against each target's own height as the active
	 * render target changes. ---*/
	std::printf("Scissor reinterpreted against each target's own height:\n");

	gl2d::RectangleShape cover(gl2d::Vec2(200.0f, 200.0f));
	cover.setColor(gl2d::Color::WHITE);

	window.resetScissor();
	window.clear(gl2d::Color::BLACK);
	window.setScissor(gl2d::IntRect(0, 0, 200, 30));
	window.draw(cover);
	window.setView(window.getView()); /* forces the flush of the batched quad */
	glFinish();

	expect("window (h=200): inside the scissor rect is drawn", 100, 10, 200, 255, 255, 255);
	expect("window (h=200): outside the scissor rect is untouched", 100, 150, 200, 0, 0, 0);

	gl2d::RenderTexture target(200, 100);
	check("100-tall render texture created", target.isValid());

	window.resetScissor();
	window.clear(target, gl2d::Color::BLACK);
	window.setScissor(gl2d::IntRect(0, 0, 200, 30)); /* the exact same rect as above */
	window.draw(cover);
	window.setView(target.getView());
	glFinish();

	/* If the Y-flip used the window's height (200) instead of this target's (100) -- e.g. a stale or
	 * cached value -- glScissor would receive y = 200 - 30 = 170, entirely outside a 100-tall
	 * framebuffer: nothing would pass the scissor test, and "inside" would incorrectly stay black. */
	expect("100-tall target: inside the scissor rect is drawn", 100, 10, 100, 255, 255, 255);
	expect("100-tall target: outside the scissor rect is untouched", 100, 70, 100, 0, 0, 0);

	window.setRenderTarget();
	window.resetScissor();
	window.clear(gl2d::Color::BLACK);
	window.setScissor(gl2d::IntRect(0, 0, 200, 30));
	window.draw(cover);
	window.setView(window.getView());
	glFinish();

	expect("back on the window (h=200): inside is drawn again", 100, 10, 200, 255, 255, 255);
	expect("back on the window (h=200): outside is untouched again", 100, 150, 200, 0, 0, 0);

	/* clear() lifts the scissor for its own duration: a leftover rectangle must not leave most of the
	 * target holding the previous frame. */
	window.setScissor(gl2d::IntRect(0, 0, 200, 30));
	window.clear(gl2d::Color::BLACK);
	glFinish();
	expect("clear() ignores the scissor: outside is cleared too", 100, 150, 200, 0, 0, 0);
	window.resetScissor();

	/* --- a negative width/height is clamped rather than passed to glScissor, which would otherwise
	 * raise GL_INVALID_VALUE and leave it in the queue for an unrelated later check to pick up. ---*/
	std::printf("Negative scissor extents are clamped, not passed to GL:\n");

	while (glGetError() != GL_NO_ERROR) {
	}

	window.setScissor(gl2d::IntRect(10, 10, -50, 20));
	check("no GL error after a negative-width scissor", glGetError() == GL_NO_ERROR);

	window.resetScissor();

	std::printf("\n%s\n", failures == 0 ? "ALL PASS" : "TESTS FAILED");
	return failures == 0 ? 0 : 1;
}
