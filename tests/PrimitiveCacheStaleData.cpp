#include "gl2d/Gl2d.hpp"
#include <glad/gl.h>
#include <cstdio>

static int fails = 0;
/* h - 1 - sy, not h - sy: row h - 1 is the last valid one, so the latter is off by one -- see
 * tests/README.md's note on flipped coordinates. Immaterial to every region-interior check below,
 * which samples well inside a triangle, but not to the single-pixel point check at the very end. */
static void pixelIs(const char* what, int sx, int sy, int h, int r, int g, int b) {
	unsigned char p[4] = {0, 0, 0, 0};
	glReadPixels(sx, h - 1 - sy, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, p);
	bool ok = p[0] == r && p[1] == g && p[2] == b;
	std::printf("  %-58s %3d %3d %3d (expected %3d %3d %3d) %s\n", what, p[0], p[1], p[2], r, g, b,
			ok ? "OK" : "FAIL");
	if (!ok) ++fails;
}

/* A GL_POINTS point of size 1 centered on an *integer* coordinate sits exactly on a pixel corner,
 * so which of the two adjoining pixels claims it is a rasterizer tie-break rather than something
 * this engine decides (this driver picks the lower column: a vertex at x = 20 inks column 19).
 * Pinning the check to one exact pixel would test the driver, not the cache, so scan the 3x3
 * neighbourhood of the vertex instead -- still tight enough that a point drawn from stale or
 * missing cache data, i.e. nowhere at all, fails. */
static void pixelNearIs(const char* what, int sx, int sy, int h, int r, int g, int b) {
	bool ok = false;
	for (int y = sy - 1; y <= sy + 1 && !ok; ++y) {
		for (int x = sx - 1; x <= sx + 1 && !ok; ++x) {
			unsigned char p[4] = {0, 0, 0, 0};
			glReadPixels(x, h - 1 - y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, p);
			ok = p[0] == r && p[1] == g && p[2] == b;
		}
	}
	std::printf("  %-58s (expected %3d %3d %3d within 1px) %s\n", what, r, g, b, ok ? "OK" : "FAIL");
	if (!ok) ++fails;
}
static void check(const char* what, bool ok) {
	std::printf("  %-58s %s\n", what, ok ? "OK" : "FAIL");
	if (!ok) ++fails;
}

/* Redraws `array` from scratch (clear + draw + flush) and samples one pixel, so each check below
 * isolates exactly one PrimitiveCache rebuild condition -- geometry, transform, or vertex count --
 * from the others. Triangle A sits at (20,20)-(60,20)-(20,60), sampled at its interior point (30,30)
 * (strictly inside: 30+30 < 80, the hypotenuse's x+y); triangle B, appended later, sits at
 * (70,20)-(110,20)-(70,60), sampled at its interior point (85,30). */
static void drawAndCheck(gl2d::RenderWindow& window, gl2d::PrimitiveArray& array, int h,
		const char* what, int sx, int sy, int r, int g, int b) {
	window.clear(gl2d::Color(0, 0, 0));
	window.draw(array);
	window.setView(window.getView());
	glFinish();
	pixelIs(what, sx, sy, h, r, g, b);
}

int main() {
	gl2d::WindowProps props("PrimitiveCacheStaleData", 200, 200);
	gl2d::RenderWindow window(props);

	if (!window.getNativeWindow()) {
		std::printf("SKIP: no OpenGL context available\n");
		return 77;
	}
	const int h = window.getHeight();

	gl2d::PrimitiveArray triangle(gl2d::PrimitiveType::Triangles);
	triangle.append(gl2d::Vertex(gl2d::Vec2(20.0f, 20.0f), gl2d::Color(255, 0, 0)));
	triangle.append(gl2d::Vertex(gl2d::Vec2(60.0f, 20.0f), gl2d::Color(255, 0, 0)));
	triangle.append(gl2d::Vertex(gl2d::Vec2(20.0f, 60.0f), gl2d::Color(255, 0, 0)));

	std::printf("A PrimitiveArray redrawn unchanged still renders (cache hit path):\n");
	drawAndCheck(window, triangle, h, "first draw (cache built)", 30, 30, 255, 0, 0);
	drawAndCheck(window, triangle, h, "second draw, nothing changed (cache reused)", 30, 30, 255, 0, 0);
	check("no GL error reusing the cache", glGetError() == GL_NO_ERROR);

	std::printf("Mutating a vertex through operator[] invalidates the cache, not stale data:\n");
	triangle[0].color = gl2d::Color(0, 255, 0);
	triangle[1].color = gl2d::Color(0, 255, 0);
	triangle[2].color = gl2d::Color(0, 255, 0);
	drawAndCheck(window, triangle, h, "color change picked up, not the cached red", 30, 30, 0, 255, 0);

	std::printf("Appending vertices invalidates the cache, without disturbing the old ones:\n");
	triangle.append(gl2d::Vertex(gl2d::Vec2(70.0f, 20.0f), gl2d::Color(0, 0, 255)));
	triangle.append(gl2d::Vertex(gl2d::Vec2(110.0f, 20.0f), gl2d::Color(0, 0, 255)));
	triangle.append(gl2d::Vertex(gl2d::Vec2(70.0f, 60.0f), gl2d::Color(0, 0, 255)));
	window.clear(gl2d::Color(0, 0, 0));
	window.draw(triangle);
	window.setView(window.getView());
	glFinish();
	pixelIs("triangle A untouched", 30, 30, h, 0, 255, 0);
	pixelIs("appended triangle B renders", 85, 30, h, 0, 0, 255);

	std::printf("setPosition (transform change, vertices unchanged) invalidates the cache:\n");
	triangle.setPosition(gl2d::Vec2(100.0f, 0.0f));
	window.clear(gl2d::Color(0, 0, 0));
	window.draw(triangle);
	window.setView(window.getView());
	glFinish();
	pixelIs("old position no longer covered", 30, 30, h, 0, 0, 0);
	pixelIs("new (shifted) position covered", 130, 30, h, 0, 255, 0);
	triangle.setPosition(gl2d::Vec2(0.0f, 0.0f));

	std::printf("resize() shrinking the array invalidates the cache:\n");
	triangle.resize(3);
	window.clear(gl2d::Color(0, 0, 0));
	window.draw(triangle);
	window.setView(window.getView());
	glFinish();
	pixelIs("triangle A still there", 30, 30, h, 0, 255, 0);
	pixelIs("dropped triangle B no longer renders", 85, 30, h, 0, 0, 0);

	std::printf("clear() leaves no stale geometry behind:\n");
	triangle.clear();
	window.clear(gl2d::Color(10, 10, 10));
	window.draw(triangle);
	window.setView(window.getView());
	glFinish();
	pixelIs("cleared array draws nothing", 30, 30, h, 10, 10, 10);

	std::printf("setPrimitiveType alone (no vertex/transform change) reuses the cache:\n");
	triangle.append(gl2d::Vertex(gl2d::Vec2(20.0f, 20.0f), gl2d::Color(255, 255, 0)));
	triangle.append(gl2d::Vertex(gl2d::Vec2(60.0f, 20.0f), gl2d::Color(255, 255, 0)));
	triangle.append(gl2d::Vertex(gl2d::Vec2(20.0f, 60.0f), gl2d::Color(255, 255, 0)));
	drawAndCheck(window, triangle, h, "drawn once as Triangles", 30, 30, 255, 255, 0);
	triangle.setPrimitiveType(gl2d::PrimitiveType::Points);
	window.clear(gl2d::Color(0, 0, 0));
	window.draw(triangle);
	window.setView(window.getView());
	glFinish();
	pixelIs("as Points, the fill is gone", 30, 30, h, 0, 0, 0);
	pixelNearIs("as Points, a vertex still lands", 20, 20, h, 255, 255, 0);
	check("no GL error switching primitive type on a reused cache", glGetError() == GL_NO_ERROR);

	std::printf("\n%s\n", fails == 0 ? "ALL PASS" : "TESTS FAILED");
	return fails == 0 ? 0 : 1;
}
