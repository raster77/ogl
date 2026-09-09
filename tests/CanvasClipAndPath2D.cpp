#include "gl2d/Gl2d.hpp"
#include <glad/gl.h>
#include <cstdio>
#include <cmath>

static int fails = 0;
static void check(const char* what, bool ok, const char* detail = "") {
	std::printf("  %-70s %s%s\n", what, ok ? "OK" : "FAIL", ok ? "" : detail);
	if (!ok) ++fails;
}
static void pixelIs(const char* what, int sx, int sy, int h, int r, int g, int b) {
	unsigned char p[4] = {0,0,0,0};
	glReadPixels(sx, h - sy, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, p);
	bool ok = p[0] == r && p[1] == g && p[2] == b;
	std::printf("  %-70s %3d %3d %3d (expected %3d %3d %3d) %s\n", what, p[0], p[1], p[2], r, g, b,
			ok ? "OK" : "FAIL");
	if (!ok) ++fails;
}
static void flush(gl2d::RenderWindow& window) {
	window.setView(window.getView());
	glFinish();
}

int main() {
	gl2d::WindowProps props("CanvasClipAndPath2D", 240, 240);
	gl2d::RenderWindow window(props);

	if (!window.getNativeWindow()) {
		std::printf("SKIP: no OpenGL context available\n");
		return 77;
	}
	const int h = window.getHeight();
	gl2d::Canvas canvas(window);

	std::printf("clip() is exact, not bounding-box-only (circle clip masks its own bbox corners):\n");
	window.clear(gl2d::Color(0, 0, 0));
	canvas.save();
	canvas.beginPath();
	canvas.arc(120, 120, 50, 0, 6.2831853f);
	canvas.clip();
	canvas.setFillColor(gl2d::Color(255, 200, 0));
	canvas.fillRect(0, 0, 240, 240);
	canvas.restore();
	flush(window);
	pixelIs("center of the circle is filled", 120, 120, h, 255, 200, 0);
	pixelIs("bbox corner (inside the old bbox, outside the circle) stays clear", 72, 72, h, 0, 0, 0);
	pixelIs("well outside the bbox stays clear", 10, 10, h, 0, 0, 0);

	std::printf("clip() composes across nesting (rect intersected with a smaller circle):\n");
	window.clear(gl2d::Color(0, 0, 0));
	canvas.save();
	canvas.beginPath();
	canvas.rect(50, 50, 100, 100);
	canvas.clip();
	{
		canvas.save();
		canvas.beginPath();
		canvas.arc(100, 100, 55, 0, 6.2831853f);
		canvas.clip();
		canvas.setFillColor(gl2d::Color(255, 128, 0));
		canvas.fillRect(0, 0, 240, 240);
		flush(window);
		pixelIs("inside both rect and circle", 100, 100, h, 255, 128, 0);
		pixelIs("inside the rect but outside the (smaller) circle", 55, 55, h, 0, 0, 0);
		pixelIs("outside the rect entirely", 200, 100, h, 0, 0, 0);
		canvas.restore();
	}
	canvas.setFillColor(gl2d::Color(0, 128, 255));
	canvas.fillRect(0, 0, 240, 240);
	flush(window);
	check("restore() lifted only the nested circle clip",
			[&] {
				unsigned char p[4] = {0,0,0,0};
				glReadPixels(55, h - 55, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, p);
				return p[0] == 0 && p[1] == 128 && p[2] == 255;
			}());
	pixelIs("the outer rect clip is still active", 200, 100, h, 0, 0, 0);
	canvas.restore();
	canvas.setFillColor(gl2d::Color(255, 255, 255));
	canvas.fillRect(0, 0, 240, 240);
	flush(window);
	pixelIs("restore() to the top state lifted every clip", 200, 100, h, 255, 255, 255);

	std::printf("clip() in one save()/restore() block doesn't leak into a sibling block:\n");
	window.clear(gl2d::Color(0, 0, 0));
	canvas.save();
	canvas.beginPath();
	canvas.arc(60, 60, 30, 0, 6.2831853f);
	canvas.clip();
	canvas.setFillColor(gl2d::Color(255, 0, 0));
	canvas.fillRect(0, 0, 240, 240);
	canvas.restore();
	canvas.save();
	canvas.beginPath();
	canvas.arc(60, 60, 30, 0, 6.2831853f);
	canvas.clip();
	canvas.setFillColor(gl2d::Color(0, 0, 255));
	canvas.fillRect(0, 0, 240, 240);
	canvas.restore();
	flush(window);
	pixelIs("second (sibling) clip block draws normally, not blocked by the first's stencil",
			60, 60, h, 0, 0, 255);
	pixelIs("outside both circles stays clear", 10, 10, h, 0, 0, 0);

	std::printf("isPointInPath (default NonZero, same-winding nested rects add rather than cut a hole):\n");
	canvas.beginPath();
	canvas.rect(20, 20, 160, 160);
	canvas.rect(70, 70, 60, 60);
	check("inside the outer rect only", canvas.isPointInPath(30, 30));
	check("inside the nested rect: NonZero adds (not a hole)", canvas.isPointInPath(100, 100));
	check("inside the nested rect: EvenOdd cuts a hole",
			!canvas.isPointInPath(100, 100, gl2d::FillRule::EvenOdd));
	check("outside everything", !canvas.isPointInPath(230, 230));

	std::printf("isPointInStroke (capsule test around each segment):\n");
	canvas.beginPath();
	canvas.moveTo(50, 50);
	canvas.lineTo(150, 50);
	canvas.setLineWidth(10);
	check("on the line", canvas.isPointInStroke(100, 50));
	check("within half the line width", canvas.isPointInStroke(100, 54));
	check("past half the line width", !canvas.isPointInStroke(100, 60));
	check("well past the segment's own endpoint", !canvas.isPointInStroke(10, 50));

	std::printf("Path2D: built once, drawn/tested independently at two different transforms:\n");
	gl2d::Path2D square;
	square.rect(0, 0, 50, 50);

	window.clear(gl2d::Color(0, 0, 0));
	canvas.save();
	canvas.resetTransform();
	canvas.translate(60, 60);
	canvas.setFillColor(gl2d::Color(0, 200, 0));
	canvas.fill(square);
	canvas.restore();

	canvas.save();
	canvas.resetTransform();
	canvas.translate(150, 20);
	canvas.setFillColor(gl2d::Color(200, 0, 200));
	canvas.fill(square);
	canvas.restore();
	flush(window);
	pixelIs("first placement filled with its own color", 85, 85, h, 0, 200, 0);
	pixelIs("second placement filled with its own (different) color", 175, 45, h, 200, 0, 200);
	pixelIs("between the two placements stays clear", 130, 130, h, 0, 0, 0);

	window.clear(gl2d::Color(0, 0, 0));
	canvas.save();
	canvas.resetTransform();
	canvas.translate(60, 60);
	canvas.setStrokeColor(gl2d::Color(255, 255, 0));
	canvas.setLineWidth(6);
	canvas.stroke(square);
	flush(window);
	pixelIs("Path2D stroke draws its outline", 85, 60, h, 255, 255, 0);
	pixelIs("Path2D stroke leaves the interior untouched", 85, 85, h, 0, 0, 0);
	canvas.restore();

	canvas.resetTransform();
	canvas.translate(60, 60);
	check("isPointInPath reads an external Path2D through the current transform",
			canvas.isPointInPath(square, 85, 85));
	check("isPointInPath(path) outside the shape", !canvas.isPointInPath(square, 200, 200));
	canvas.setLineWidth(6);
	check("isPointInStroke reads an external Path2D's outline",
			canvas.isPointInStroke(square, 85, 60));
	canvas.resetTransform();

	window.clear(gl2d::Color(0, 0, 0));
	canvas.save();
	canvas.resetTransform();
	canvas.translate(60, 60);
	canvas.beginPath();
	canvas.clip(square);
	canvas.setFillColor(gl2d::Color(255, 128, 0));
	canvas.fillRect(-50, -50, 200, 200);
	flush(window);
	pixelIs("clip(path) restricts drawing to the external Path2D's shape", 85, 85, h, 255, 128, 0);
	pixelIs("clip(path) still excludes outside the shape", 200, 200, h, 0, 0, 0);
	canvas.restore();

	if (fails == 0) {
		std::printf("\nALL PASS\n");
	} else {
		std::printf("\n%d FAILURE(S)\n", fails);
	}
	return fails ? 1 : 0;
}
