#include "gl2d/Gl2d.hpp"
#include <glad/gl.h>
#include <cstdio>

/* Written while applying section 2.2 of ../code-review-engine-full.md.
 *
 * beginClipMaskBuild and endClipMaskBuild both call makeContextCurrent() first; addClipMaskLayer,
 * between them, did not -- it issued glStencilFunc/glStencilOp straight into whatever context
 * happened to be current, and only its drawPrimitives call switched to the right one, by which
 * point the stencil function it was supposed to draw under had been set somewhere else.
 *
 * Unreachable through Canvas, whose rebuildClipMask runs begin/add/end back to back with nothing in
 * between to switch contexts. It is reachable through the public clip-mask API -- these three
 * methods are public on RenderWindow, and the documentation of beginClipMaskBuild describes exactly
 * this three-call sequence -- as soon as a second window is drawn to in the middle of one, which is
 * what this test does. */

static int fails = 0;
static void check(const char* what, bool ok) {
	std::printf("  %-64s %s\n", what, ok ? "OK" : "FAIL");
	if (!ok) ++fails;
}

/* h - 1 - sy: row h - 1 is the last valid one (see README's note on flipped coordinates). */
static void pixelIs(const char* what, int sx, int sy, int h, int r, int g, int b) {
	unsigned char p[4] = {0, 0, 0, 0};
	glReadPixels(sx, h - 1 - sy, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, p);
	bool ok = p[0] == r && p[1] == g && p[2] == b;
	std::printf("  %-64s %3d %3d %3d (expected %3d %3d %3d) %s\n", what, p[0], p[1], p[2], r, g, b,
			ok ? "OK" : "FAIL");
	if (!ok) ++fails;
}

static void flush(gl2d::RenderWindow& window) {
	window.setView(window.getView());
	glFinish();
}

int main() {
	gl2d::WindowProps propsA("ClipMaskContextSwitch A", 200, 200);
	gl2d::RenderWindow windowA(propsA);

	if (!windowA.getNativeWindow()) {
		std::printf("SKIP: no OpenGL context available\n");
		return 77;
	}

	gl2d::WindowProps propsB("ClipMaskContextSwitch B", 200, 200);
	gl2d::RenderWindow windowB(propsB);
	if (!windowB.getNativeWindow()) {
		std::printf("SKIP: a second OpenGL context is not available\n");
		return 77;
	}
	const int h = windowA.getHeight();

	/* One layer covering (50,50)-(150,150), as two triangles -- what Canvas::clip would hand over for
	 * a rect(), already triangulated. */
	const gl2d::Color maskColor(255, 255, 255);
	gl2d::Vertex layer[6] = {
		gl2d::Vertex(gl2d::Vec2(50.0f, 50.0f), maskColor),
		gl2d::Vertex(gl2d::Vec2(150.0f, 50.0f), maskColor),
		gl2d::Vertex(gl2d::Vec2(150.0f, 150.0f), maskColor),
		gl2d::Vertex(gl2d::Vec2(50.0f, 50.0f), maskColor),
		gl2d::Vertex(gl2d::Vec2(150.0f, 150.0f), maskColor),
		gl2d::Vertex(gl2d::Vec2(50.0f, 150.0f), maskColor),
	};

	gl2d::RectangleShape fill(gl2d::Vec2(200.0f, 200.0f));
	fill.setColor(gl2d::Color(255, 128, 0));

	std::printf("A clip mask built across a context switch still masks correctly:\n");
	windowA.clear(gl2d::Color(0, 0, 0));
	windowA.beginClipMaskBuild();

	/* The context switch the bug needs: another window is drawn to between the begin and the
	 * addClipMaskLayer that follows. Without addClipMaskLayer's own makeContextCurrent, its
	 * glStencilFunc/glStencilOp land in windowB's context, and the layer is then drawn in windowA
	 * under whatever stencil state windowA had -- GL_ALWAYS/GL_KEEP, i.e. nothing written -- leaving
	 * an all-zero mask that the endClipMaskBuild below tests against for depth 1: nothing passes,
	 * anywhere, and the fill vanishes entirely. */
	windowB.clear(gl2d::Color(0, 0, 64));
	windowB.draw(fill);
	flush(windowB);

	windowA.addClipMaskLayer(gl2d::Mat4::identity(), layer, 6, 0);
	windowA.endClipMaskBuild(1);

	windowA.draw(fill);
	flush(windowA);

	pixelIs("inside the mask, the fill is drawn", 100, 100, h, 255, 128, 0);
	pixelIs("outside the mask, it is clipped away", 20, 20, h, 0, 0, 0);
	pixelIs("just outside the mask edge, clipped too", 40, 100, h, 0, 0, 0);

	/* Disables the stencil test again, so the control below draws unmasked. */
	windowA.endClipMaskBuild(0);

	std::printf("Control -- the same fill with no mask covers the whole window:\n");
	windowA.clear(gl2d::Color(0, 0, 0));
	windowA.draw(fill);
	flush(windowA);
	pixelIs("center", 100, 100, h, 255, 128, 0);
	pixelIs("corner that the mask clipped away above", 20, 20, h, 255, 128, 0);

	check("no GL error over the whole run", glGetError() == GL_NO_ERROR);

	std::printf("\n%s\n", fails == 0 ? "ALL PASS" : "TESTS FAILED");
	return fails == 0 ? 0 : 1;
}
