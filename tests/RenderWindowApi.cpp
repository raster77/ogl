#include "gl2d/Gl2d.hpp"
#include <glad/gl.h>
#include <cstdio>
#include <cmath>

static int fails = 0;
static void check(const char* what, bool ok, const char* detail = "") {
	std::printf("  %-50s %s%s\n", what, ok ? "OK" : "FAIL", ok ? "" : detail);
	if (!ok) ++fails;
}
static bool near2(const gl2d::Vec2& a, const gl2d::Vec2& b, float tol = 0.05f) {
	return std::fabs(a.x - b.x) < tol && std::fabs(a.y - b.y) < tol;
}
static void pixelIs(const char* what, int sx, int sy, int h, int r, int g, int b) {
	unsigned char p[4] = {0,0,0,0};
	glReadPixels(sx, h - sy, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, p);
	bool ok = p[0] == r && p[1] == g && p[2] == b;
	std::printf("  %-50s %3d %3d %3d (expected %3d %3d %3d) %s\n", what, p[0], p[1], p[2], r, g, b,
			ok ? "OK" : "FAIL");
	if (!ok) ++fails;
}

int main() {
	/* Deliberately tiny maxQuads: forces several batch flushes. */
	gl2d::WindowProps props("RenderWindowApi", 200, 200, 2);
	gl2d::RenderWindow window(props);

	/* Window creation fails with no display (headless CI, no X server). The library degrades
	 * correctly -- every draw call becomes a no-op -- but the raw GL calls below would run through
	 * function pointers glad never got to load. 77 is CTest's conventional "skipped" code. */
	if (!window.getNativeWindow()) {
		std::printf("SKIP: no OpenGL context available\n");
		return 77;
	}
	const float W = static_cast<float>(window.getWidth());
	const float H = static_cast<float>(window.getHeight());
	const int h = window.getHeight();

	std::printf("mapPixelToCoords / mapCoordsToPixel:\n");
	check("default view: pixel (0,0) -> world (0,0)",
			near2(window.mapPixelToCoords(gl2d::Vec2(0, 0)), gl2d::Vec2(0, 0)));
	check("default view: opposite corner",
			near2(window.mapPixelToCoords(gl2d::Vec2(W, H)), gl2d::Vec2(W, H)));

	gl2d::View zoom(gl2d::Vec2(1000.0f, 1000.0f), gl2d::Vec2(100.0f, 100.0f));
	check("zoomed view: screen centre -> world centre",
			near2(window.mapPixelToCoords(gl2d::Vec2(W/2, H/2), zoom), gl2d::Vec2(1000, 1000)));
	check("zoomed view: pixel (0,0) -> top-left corner",
			near2(window.mapPixelToCoords(gl2d::Vec2(0, 0), zoom), gl2d::Vec2(950, 950)));

	gl2d::View rotated(gl2d::Vec2(50.0f, 20.0f), gl2d::Vec2(300.0f, 300.0f));
	rotated.setRotation(31.0f);
	bool roundTrip = true;
	for (float px = 0; px <= W; px += 40)
		for (float py = 0; py <= H; py += 40) {
			gl2d::Vec2 p(px, py);
			if (!near2(window.mapCoordsToPixel(window.mapPixelToCoords(p, rotated), rotated), p, 0.05f))
				roundTrip = false;
		}
	check("exact round trip on a rotated, offset view", roundTrip);

	std::printf("Packed color (four normalized bytes):\n");
	window.clear(gl2d::Color(0, 0, 0));
	gl2d::RectangleShape r(gl2d::Vec2(W, H));
	r.setColor(gl2d::Color(37, 128, 200));
	window.draw(r);
	window.setView(window.getView());
	glFinish();
	pixelIs("color reproduced to the byte", 100, 100, h, 37, 128, 200);

	/* Alpha: half-opaque white over black -> grey around 128. */
	window.clear(gl2d::Color(0, 0, 0));
	gl2d::RectangleShape a(gl2d::Vec2(W, H));
	a.setColor(gl2d::Color(255, 255, 255, 128));
	window.draw(a);
	window.setView(window.getView());
	glFinish();
	unsigned char p[4] = {0,0,0,0};
	glReadPixels(100, 100, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, p);
	check("alpha blending still correct", p[0] > 120 && p[0] < 136);

	std::printf("Batch overflow (maxQuads = 2):\n");
	window.clear(gl2d::Color(0, 0, 0));
	struct { float x, y; gl2d::Color c; } quads[5] = {
		{  0.0f,   0.0f, gl2d::Color(255, 0, 0) },
		{ 150.0f,   0.0f, gl2d::Color(0, 255, 0) },
		{  0.0f, 150.0f, gl2d::Color(0, 0, 255) },
		{ 150.0f, 150.0f, gl2d::Color(255, 255, 0) },
		{  75.0f,  75.0f, gl2d::Color(255, 0, 255) },
	};
	for (const auto& q : quads) {
		gl2d::RectangleShape s(gl2d::Vec2(50.0f, 50.0f));
		s.setPosition(gl2d::Vec2(q.x, q.y));
		s.setColor(q.c);
		window.draw(s);
	}
	window.setView(window.getView());
	glFinish();
	pixelIs("quad 1 (before the first flush)",  25,  25, h, 255,   0,   0);
	pixelIs("quad 2 (before the first flush)", 175,  25, h,   0, 255,   0);
	pixelIs("quad 3 (after a flush)",         25, 175, h,   0,   0, 255);
	pixelIs("quad 4 (after a flush)",        175, 175, h, 255, 255,   0);
	pixelIs("quad 5 (third batch)",              100, 100, h, 255,   0, 255);

	std::printf("close():\n");
	check("shouldClose false before close()", !window.shouldClose());
	window.close();
	check("shouldClose true after close()", window.shouldClose());

	std::printf("\n%s\n", fails == 0 ? "ALL PASS" : "TESTS FAILED");
	return fails == 0 ? 0 : 1;
}
