/* engine-cr.md, 2.1: PrimitiveCache held its GPU buffers by shared_ptr and was implicitly
 * copyable, so `PrimitiveArray b = a;` left both arrays pointing at one VBO. Modifying b and
 * drawing it wrote b's geometry into that shared buffer; a, not dirty and not moved, then skipped
 * its rebuild and drew b's vertices -- here, a red triangle came out green. A copy of the cache
 * is now an empty cache, rebuilt on its first draw into a buffer of its own. */
#include "gl2d/Gl2d.hpp"
#include <glad/gl.h>
#include <cstdio>

static int fails = 0;
static void pixelIs(const char* what, int sx, int sy, int h, int r, int g, int b) {
	unsigned char p[4] = {0, 0, 0, 0};
	glReadPixels(sx, h - 1 - sy, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, p);
	bool ok = p[0] == r && p[1] == g && p[2] == b;
	std::printf("  %-58s %3d %3d %3d (expected %3d %3d %3d) %s\n", what, p[0], p[1], p[2], r, g, b,
			ok ? "OK" : "FAIL");
	if (!ok) ++fails;
}

static void setColor(gl2d::PrimitiveArray& array, const gl2d::Color& color) {
	for (std::size_t i = 0; i < array.getVertexCount(); ++i) {
		array[i].color = color;
	}
}

/* Draws `array` alone on a black frame and samples (30,30), inside the triangle
 * (20,20)-(60,20)-(20,60) every array below starts as. */
static void drawAndCheck(gl2d::RenderWindow& window, const gl2d::PrimitiveArray& array, int h,
		const char* what, int r, int g, int b) {
	window.clear(gl2d::Color(0, 0, 0));
	window.draw(array);
	window.setView(window.getView());
	glFinish();
	pixelIs(what, 30, 30, h, r, g, b);
}

int main() {
	gl2d::WindowProps props("PrimitiveArrayCopy", 200, 200);
	gl2d::RenderWindow window(props);

	if (!window.getNativeWindow()) {
		std::printf("SKIP: no OpenGL context available\n");
		return 77;
	}
	const int h = window.getHeight();

	gl2d::PrimitiveArray a(gl2d::PrimitiveType::Triangles);
	a.append(gl2d::Vertex(gl2d::Vec2(20.0f, 20.0f), gl2d::Color(255, 0, 0)));
	a.append(gl2d::Vertex(gl2d::Vec2(60.0f, 20.0f), gl2d::Color(255, 0, 0)));
	a.append(gl2d::Vertex(gl2d::Vec2(20.0f, 60.0f), gl2d::Color(255, 0, 0)));

	std::printf("Copy construction, same vertex count:\n");
	drawAndCheck(window, a, h, "original, cache built before the copy", 255, 0, 0);
	gl2d::PrimitiveArray b = a;
	drawAndCheck(window, b, h, "fresh copy draws the original's geometry", 255, 0, 0);
	setColor(b, gl2d::Color(0, 255, 0));
	drawAndCheck(window, b, h, "modified copy", 0, 255, 0);
	drawAndCheck(window, a, h, "original, unaffected by the copy's rebuild", 255, 0, 0);

	std::printf("Copy assignment, then a different vertex count:\n");
	gl2d::PrimitiveArray c(gl2d::PrimitiveType::Triangles);
	c.append(gl2d::Vertex(gl2d::Vec2(0.0f, 0.0f), gl2d::Color(0, 0, 255)));
	c.append(gl2d::Vertex(gl2d::Vec2(1.0f, 0.0f), gl2d::Color(0, 0, 255)));
	c.append(gl2d::Vertex(gl2d::Vec2(0.0f, 1.0f), gl2d::Color(0, 0, 255)));
	drawAndCheck(window, c, h, "assignee drawn once, so its own cache exists", 0, 0, 0);
	c = a;
	drawAndCheck(window, c, h, "assigned copy draws the source's geometry", 255, 0, 0);
	setColor(c, gl2d::Color(0, 0, 255));
	/* Six more vertices far from the sampled pixel: a shared buffer would be regrown to 9. */
	for (int i = 0; i < 6; ++i) {
		c.append(gl2d::Vertex(gl2d::Vec2(150.0f + i, 150.0f), gl2d::Color(0, 0, 255)));
	}
	drawAndCheck(window, c, h, "grown copy", 0, 0, 255);
	drawAndCheck(window, a, h, "original, unaffected by the copy's regrowth", 255, 0, 0);

	std::printf("Move keeps the cache working:\n");
	gl2d::PrimitiveArray d = std::move(b);
	drawAndCheck(window, d, h, "moved-to array", 0, 255, 0);

	if (glGetError() != GL_NO_ERROR) {
		std::printf("  GL error raised                                           FAIL\n");
		++fails;
	}

	std::printf(fails == 0 ? "PASS\n" : "FAIL (%d)\n", fails);
	return fails == 0 ? 0 : 1;
}
