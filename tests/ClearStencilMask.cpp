#include "gl2d/Gl2d.hpp"
#include <glad/gl.h>
#include <cstdio>

/* Written while applying section 2.1 of ../code-review-engine-full.md.
 *
 * glClear is subject to the stencil *write mask*. endClipMaskBuild leaves it at 0x00 once a clip
 * mask has been built, so without RenderWindow::clear restoring it to 0xFF first, its
 * GL_STENCIL_BUFFER_BIT is a silent no-op from the first Canvas::clip() of an application onward,
 * and the stencil buffer keeps the previous frame's values forever.
 *
 * Nothing renders wrong today -- clear() also calls glDisable(GL_STENCIL_TEST), and
 * beginClipMaskBuild rearms the mask before its own clear -- so a pixel check would prove nothing
 * either way. This reads the stencil buffer directly instead (glReadPixels with GL_STENCIL_INDEX),
 * which is the only place the bug is observable at all, and the only thing that would catch it
 * before some future draw path starts relying on clear() handing it a blank stencil. */

static int fails = 0;
static void check(const char* what, bool ok) {
	std::printf("  %-64s %s\n", what, ok ? "OK" : "FAIL");
	if (!ok) ++fails;
}

/* h - 1 - sy: row h - 1 is the last valid one (see README's note on flipped coordinates). */
static unsigned char stencilAt(int sx, int sy, int h) {
	unsigned char value = 0;
	glReadPixels(sx, h - 1 - sy, 1, 1, GL_STENCIL_INDEX, GL_UNSIGNED_BYTE, &value);
	return value;
}

static void stencilIs(const char* what, int sx, int sy, int h, unsigned char expected) {
	unsigned char value = stencilAt(sx, sy, h);
	bool ok = value == expected;
	std::printf("  %-64s %3u (expected %3u) %s\n", what, value, expected, ok ? "OK" : "FAIL");
	if (!ok) ++fails;
}

/* Leaves the target's stencil buffer written (nonzero inside the rect, 0 outside) and the write
 * mask at 0x00, exactly as an application's first Canvas::clip() does.
 *
 * Deliberately does *not* restore(): popping the clip rebuilds the mask, and that rebuild clears
 * the stencil buffer itself (beginClipMaskBuild, whose own glStencilMask(0xFF) was never the bug),
 * so a restored clip would hand clear() an already-blank buffer and the check below would pass
 * either way. A clip left active across a frame boundary is the reachable case anyway -- clear()
 * documents handling exactly that. */
static void buildAClipMask(gl2d::Canvas& canvas) {
	canvas.save();
	canvas.beginPath();
	canvas.rect(50.0f, 50.0f, 100.0f, 100.0f);
	canvas.clip();
	canvas.setFillColor(gl2d::Color(255, 200, 0));
	canvas.fillRect(0.0f, 0.0f, 200.0f, 200.0f);
}

int main() {
	gl2d::WindowProps props("ClearStencilMask", 200, 200);
	gl2d::RenderWindow window(props);

	if (!window.getNativeWindow()) {
		std::printf("SKIP: no OpenGL context available\n");
		return 77;
	}
	const int h = window.getHeight();
	gl2d::Canvas canvas(window);

	std::printf("A clip mask really does write the stencil buffer (control):\n");
	window.clear(gl2d::Color(0, 0, 0));
	buildAClipMask(canvas);
	glFinish();
	/* Not an assertion about the depth value itself (that is beginClipMaskBuild/addClipMaskLayer's
	 * business, covered by CanvasClipAndPath2D.cpp) -- only that something nonzero is there, so the
	 * clear() checks below have something to fail on. */
	check("inside the clip shape, the stencil is nonzero", stencilAt(100, 100, h) != 0);
	stencilIs("outside the clip shape, the stencil is still 0", 10, 10, h, 0);

	std::printf("clear(Color) zeroes the stencil buffer, mask restored:\n");
	window.clear(gl2d::Color(0, 0, 0));
	glFinish();
	stencilIs("inside the former clip shape", 100, 100, h, 0);
	stencilIs("outside it", 10, 10, h, 0);

	std::printf("...and again on a second frame, with another mask built in between:\n");
	canvas.restore();
	buildAClipMask(canvas);
	window.clear(gl2d::Color(0, 0, 0));
	glFinish();
	stencilIs("inside the former clip shape", 100, 100, h, 0);
	canvas.restore();

	std::printf("clear(RenderTexture&, Color) does the same on a render target:\n");
	gl2d::RenderTexture target(200, 200);
	check("the render target allocated", target.isValid());
	if (target.isValid()) {
		window.clear(target, gl2d::Color(0, 0, 0));
		buildAClipMask(canvas);
		glFinish();
		check("inside the clip shape, the target's stencil is nonzero", stencilAt(100, 100, h) != 0);

		window.clear(target, gl2d::Color(0, 0, 0));
		glFinish();
		stencilIs("inside the former clip shape, after clear", 100, 100, h, 0);

		canvas.restore();
		/* Back to the window, so nothing below reads the target's framebuffer by accident. */
		window.setRenderTarget();
	}

	check("no GL error over the whole run", glGetError() == GL_NO_ERROR);

	std::printf("\n%s\n", fails == 0 ? "ALL PASS" : "TESTS FAILED");
	return fails == 0 ? 0 : 1;
}
