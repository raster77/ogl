/* Canvas bugs found by a review of Canvas.cpp.
 *
 * - fill() tested each subpath's first point for nesting, so a hole touching its outline there was filled
 *   solid or emptied the whole shape.
 * - An opaque stroke under Xor/Lighter/... blended its joints twice.
 * - strokeText blended each glyph 8 times over itself, so globalAlpha looked ignored.
 * - A source rectangle of a RenderTexture came out as the vertically mirrored region.
 * - restore() rebuilt the parent clip under whatever view was active by then.
 * - The blur of a text shadow grew with the canvas scale.
 * - A closed full circle had a notch at its start angle.
 * - A curve after a non-finite arc() read past an empty vector.
 * - A clip still active at the next clear() shrank to its bounding box.
 *
 * Run from the repository root (loads assets/Roboto-Regular.ttf). */
#include "gl2d/Gl2d.hpp"
#include <glad/gl.h>
#include <cmath>
#include <cstdio>
#include <limits>
#include <memory>

static int fails = 0;
static int height = 0;

static void check(const char* what, bool ok) {
	std::printf("  %-70s %s\n", what, ok ? "OK" : "FAIL");
	if (!ok) ++fails;
}

static void flush(gl2d::RenderWindow& window) {
	window.setView(window.getView());
	glFinish();
}

static int redAt(int x, int y) {
	unsigned char pixel[4] = {0, 0, 0, 0};
	glReadPixels(x, height - 1 - y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
	return pixel[0];
}

static int brightestRed(int left, int top, int right, int bottom) {
	int brightest = 0;
	for (int y = top; y < bottom; ++y) {
		for (int x = left; x < right; ++x) {
			brightest = std::max(brightest, redAt(x, y));
		}
	}
	return brightest;
}

static int litColumns(int top, int bottom) {
	int count = 0;
	for (int x = 0; x < 240; ++x) {
		count += brightestRed(x, top, x + 1, bottom) > 0 ? 1 : 0;
	}
	return count;
}

static void touchingHole(gl2d::Canvas& canvas, float holeX, float holeY) {
	canvas.beginPath();
	canvas.moveTo(20.0f, 20.0f);
	canvas.lineTo(140.0f, 20.0f);
	canvas.lineTo(140.0f, 140.0f);
	canvas.lineTo(20.0f, 140.0f);
	canvas.closePath();
	canvas.moveTo(holeX, holeY);
	canvas.lineTo(100.0f, 60.0f);
	canvas.lineTo(60.0f, 100.0f);
	canvas.closePath();
}

int main() {
	/* Unbuffered: a crash in one section must not lose the results of the earlier ones. */
	std::setvbuf(stdout, nullptr, _IONBF, 0);
	gl2d::WindowProps props("CanvasReviewFixes", 240, 240);
	gl2d::RenderWindow window(props);

	if (!window.getNativeWindow()) {
		std::printf("SKIP: no OpenGL context available\n");
		return 77;
	}
	height = window.getHeight();
	gl2d::Canvas canvas(window);
	const gl2d::Color black(0, 0, 0);
	const gl2d::Color red(255, 0, 0);
	canvas.setFillColor(red);
	canvas.setStrokeColor(red);

	std::printf("fill() of a hole touching its outline:\n");
	/* Touches on the right and bottom: there pointInPolygon calls a boundary point outside. */
	window.clear(black);
	touchingHole(canvas, 140.0f, 140.0f);
	canvas.fill(gl2d::FillRule::EvenOdd);
	flush(window);
	check("shared corner: the hole is empty", redAt(100, 100) == 0);
	check("shared corner: the rest is filled", redAt(40, 120) == 255);
	window.clear(black);
	touchingHole(canvas, 140.0f, 80.0f);
	canvas.fill(gl2d::FillRule::EvenOdd);
	flush(window);
	check("corner on an edge: the hole is empty", redAt(100, 80) == 0);
	check("corner on an edge: the rest is filled", redAt(40, 120) == 255);

	std::printf("opaque stroke under Xor:\n");
	window.clear(gl2d::Color(0, 0, 0, 0));
	canvas.save();
	canvas.setGlobalCompositeOperation(gl2d::CompositeOperation::Xor);
	canvas.setLineWidth(30.0f);
	canvas.beginPath();
	canvas.moveTo(50.0f, 50.0f);
	canvas.lineTo(150.0f, 50.0f);
	canvas.lineTo(150.0f, 150.0f);
	canvas.stroke();
	canvas.restore();
	flush(window);
	/* Where the two segment quads overlap, outside the triangle closing the joint. */
	check("the joint's overlap is painted once", redAt(137, 62) == 255);

	std::printf("translucent strokeText:\n");
	auto font = std::make_shared<gl2d::Font>("assets/Roboto-Regular.ttf");
	check("the font loaded", font->isValid());
	window.clear(black);
	canvas.save();
	canvas.setFont(font);
	canvas.setCharacterSize(80.0f);
	canvas.setLineWidth(6.0f);
	canvas.setGlobalAlpha(0.5f);
	canvas.strokeText("HI", 60.0f, 150.0f);
	canvas.restore();
	flush(window);
	const int strokeBrightest = brightestRed(40, 60, 200, 170);
	check("never more opaque than globalAlpha", strokeBrightest >= 120 && strokeBrightest <= 130);

	std::printf("text shadow blur under a scaled transform:\n");
	int shadowWidth[2] = {0, 0};
	for (int i = 0; i < 2; ++i) {
		const float scale = i == 0 ? 1.0f : 4.0f;
		window.clear(black);
		canvas.save();
		canvas.scale(scale, scale);
		canvas.setFont(font);
		canvas.setCharacterSize(80.0f / scale);
		canvas.setFillColor(gl2d::Color(0, 0, 0, 0));
		canvas.setShadowColor(red);
		canvas.setShadowBlur(16.0f);
		canvas.fillText("I", 100.0f / scale, 150.0f / scale);
		canvas.restore();
		flush(window);
		shadowWidth[i] = litColumns(60, 180);
	}
	check("same shadow width at scale 1 and 4",
			shadowWidth[0] > 0 && std::abs(shadowWidth[0] - shadowWidth[1]) <= 2);

	std::printf("source rectangle of a RenderTexture:\n");
	gl2d::RenderTexture target(64, 64);
	window.clear(target, gl2d::Color(0, 0, 255));
	gl2d::Canvas targetCanvas(window);
	targetCanvas.setFillColor(red);
	targetCanvas.fillRect(0.0f, 0.0f, 64.0f, 32.0f);
	window.display(target);
	window.setRenderTarget();
	window.clear(black);
	canvas.drawImage(target.getTexture(), 0.0f, 0.0f, 64.0f, 32.0f, 20.0f, 20.0f, 64.0f, 32.0f);
	flush(window);
	check("the top half is the top half", redAt(50, 36) == 255);

	std::printf("restore() after the view changed:\n");
	window.clear(black);
	canvas.save();
	canvas.beginPath();
	canvas.rect(20.0f, 20.0f, 60.0f, 60.0f);
	canvas.clip();
	gl2d::View scrolled = window.getDefaultView();
	scrolled.setCenter(scrolled.getCenter() + gl2d::Vec2(100.0f, 100.0f));
	window.setView(scrolled);
	canvas.save();
	canvas.beginPath();
	canvas.rect(0.0f, 0.0f, 400.0f, 400.0f);
	canvas.clip();
	canvas.restore();
	window.setView(window.getDefaultView());
	canvas.fillRect(0.0f, 0.0f, 240.0f, 240.0f);
	canvas.restore();
	flush(window);
	check("the outer clip stayed where it was made", redAt(30, 30) == 255 && redAt(70, 70) == 255);
	check("and still clips", redAt(100, 100) == 0);

	std::printf("clip() across a clear():\n");
	window.clear(black);
	canvas.save();
	canvas.beginPath();
	canvas.arc(120.0f, 120.0f, 50.0f, 0.0f, 6.2831853f);
	canvas.clip();
	window.clear(black);
	canvas.fillRect(0.0f, 0.0f, 240.0f, 240.0f);
	flush(window);
	check("inside the circle is filled", redAt(120, 120) == 255);
	check("its bounding box corner is not", redAt(74, 74) == 0);
	canvas.restore();

	std::printf("closed full circle:\n");
	window.clear(black);
	canvas.save();
	canvas.setLineWidth(40.0f);
	canvas.beginPath();
	canvas.arc(120.0f, 120.0f, 80.0f, 0.0f, 6.2831853f);
	canvas.closePath();
	canvas.stroke();
	canvas.restore();
	flush(window);
	bool whole = true;
	for (int y = 118; y <= 121; ++y) {
		whole = whole && redAt(218, y) == 255;
	}
	check("no notch at the start angle", whole);

	std::printf("curve after a non-finite arc():\n");
	gl2d::Path2D path;
	const float nan = std::numeric_limits<float>::quiet_NaN();
	path.arc(10.0f, 10.0f, 5.0f, 0.0f, nan);
	path.quadraticCurveTo(1.0f, 1.0f, 2.0f, 2.0f);
	path.beginPath();
	path.ellipse(10.0f, 10.0f, 5.0f, 5.0f, 0.0f, 0.0f, nan);
	path.bezierCurveTo(1.0f, 1.0f, 2.0f, 2.0f, 3.0f, 3.0f);
	check("starts at the curve's end point",
			path.getSubpaths().size() == 1 && path.getSubpaths()[0].points.size() == 1);

	std::printf("\n%s\n", fails == 0 ? "ALL PASS" : "TESTS FAILED");
	return fails == 0 ? 0 : 1;
}
