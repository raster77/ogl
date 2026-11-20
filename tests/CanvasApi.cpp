#include "gl2d/Gl2d.hpp"
#include <glad/gl.h>
#include <cstdlib>
#include <algorithm>
#include <cstdio>
#include <cstdint>
#include <memory>
#include <vector>

static int fails = 0;
static void check(const char* what, bool ok, const char* detail = "") {
	std::printf("  %-50s %s%s\n", what, ok ? "OK" : "FAIL", ok ? "" : detail);
	if (!ok) ++fails;
}
static void pixelIs(const char* what, int sx, int sy, int h, int r, int g, int b) {
	unsigned char p[4] = {0,0,0,0};
	glReadPixels(sx, h - sy, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, p);
	bool ok = p[0] == r && p[1] == g && p[2] == b;
	std::printf("  %-50s %3d %3d %3d (expected %3d %3d %3d) %s\n", what, p[0], p[1], p[2], r, g, b,
			ok ? "OK" : "FAIL");
	if (!ok) ++fails;
}
/* Region-level checks for fillText below: a glyph's exact ink pixels are font-specific (and, unlike
 * a solid-color shape, softened by anti-aliased coverage at the edges), so rather than picking one
 * magic pixel these scan a whole rectangle for "any pixel differs from the background" (or doesn't),
 * which holds regardless of Roboto's exact glyph shapes. */
static bool regionHasInk(int x0, int y0, int x1, int y1, int h, int bgR, int bgG, int bgB) {
	int width = x1 - x0;
	int height = y1 - y0;
	if (width <= 0 || height <= 0) {
		return false;
	}

	std::vector<unsigned char> pixels(static_cast<std::size_t>(width) * height * 4);
	glReadPixels(x0, h - y1, width, height, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
	for (std::size_t i = 0; i < pixels.size(); i += 4) {
		if (pixels[i] != bgR || pixels[i + 1] != bgG || pixels[i + 2] != bgB) {
			return true;
		}
	}
	return false;
}

/* Catches a bug regionHasInk can't: fillText once sampled a glyph quad from the *whole* font atlas
 * texture instead of that glyph's own texCoordMin/texCoordMax sub-rect (a missing pair of arguments
 * to drawQuad) -- still "ink somewhere in the box" by regionHasInk's test, but visibly wrong (see
 * the fix's commit). Measured on "Hi" at 50px in this test's own 240x240 window: a correctly cropped
 * glyph box is ~11% covered, while the whole 512x512 atlas -- mostly padding between 224 sparsely
 * packed glyphs -- squeezed into that same small box averages down to ~3%. */
static float inkCoverageFraction(int x0, int y0, int x1, int y1, int h, int bgR, int bgG, int bgB) {
	int width = x1 - x0;
	int height = y1 - y0;
	if (width <= 0 || height <= 0) {
		return 0.0f;
	}

	std::vector<unsigned char> pixels(static_cast<std::size_t>(width) * height * 4);
	glReadPixels(x0, h - y1, width, height, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
	int inkCount = 0;
	int total = width * height;
	for (std::size_t i = 0; i < pixels.size(); i += 4) {
		if (pixels[i] != bgR || pixels[i + 1] != bgG || pixels[i + 2] != bgB) {
			++inkCount;
		}
	}
	return static_cast<float>(inkCount) / static_cast<float>(total);
}

static int maxRedInRegion(int x0, int y0, int x1, int y1, int h) {
	int width = x1 - x0;
	int height = y1 - y0;
	if (width <= 0 || height <= 0) {
		return 0;
	}

	std::vector<unsigned char> pixels(static_cast<std::size_t>(width) * height * 4);
	glReadPixels(x0, h - y1, width, height, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
	int maxRed = 0;
	for (std::size_t i = 0; i < pixels.size(); i += 4) {
		maxRed = std::max(maxRed, static_cast<int>(pixels[i]));
	}
	return maxRed;
}

/* Composite-operation checks below compare against the value a browser's own compositing formula
 * produces, which lands a few levels off whatever the blender rounds to -- hence a tolerance rather
 * than pixelIs's exact match. */
static void pixelNear(const char* what, int sx, int sy, int h, int r, int g, int b, int tolerance) {
	unsigned char p[4] = {0,0,0,0};
	glReadPixels(sx, h - sy, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, p);
	bool ok = std::abs(static_cast<int>(p[0]) - r) <= tolerance
			&& std::abs(static_cast<int>(p[1]) - g) <= tolerance
			&& std::abs(static_cast<int>(p[2]) - b) <= tolerance;
	std::printf("  %-50s %3d %3d %3d (expected %3d %3d %3d +/-%d) %s\n", what, p[0], p[1], p[2],
			r, g, b, tolerance, ok ? "OK" : "FAIL");
	if (!ok) ++fails;
}

static void flush(gl2d::RenderWindow& window) {
	/* Forces the pending batch out without swapping buffers, which would leave the back buffer
	 * (what glReadPixels below reads) undefined -- same trick RenderWindowApi.cpp uses. */
	window.setView(window.getView());
	glFinish();
}

int main() {
	gl2d::WindowProps props("CanvasApi", 240, 240);
	gl2d::RenderWindow window(props);

	if (!window.getNativeWindow()) {
		std::printf("SKIP: no OpenGL context available\n");
		return 77;
	}
	const int h = window.getHeight();
	gl2d::Canvas canvas(window);

	std::printf("fillRect:\n");
	window.clear(gl2d::Color(0, 0, 0));
	canvas.setFillColor(gl2d::Color(37, 128, 200));
	canvas.fillRect(50, 50, 40, 40);
	flush(window);
	pixelIs("inside the rect", 70, 70, h, 37, 128, 200);
	pixelIs("outside the rect", 10, 10, h, 0, 0, 0);

	std::printf("strokeRect (centered on the edges):\n");
	window.clear(gl2d::Color(0, 0, 0));
	canvas.setStrokeColor(gl2d::Color(255, 0, 0));
	canvas.setLineWidth(6);
	canvas.strokeRect(50, 50, 80, 80);
	flush(window);
	pixelIs("top edge", 90, 50, h, 255, 0, 0);
	pixelIs("interior (not filled)", 90, 90, h, 0, 0, 0);
	pixelIs("outside the ring", 90, 20, h, 0, 0, 0);

	std::printf("clearRect (overwrites to (0,0,0,0), not blended):\n");
	window.clear(gl2d::Color(0, 0, 0));
	canvas.setFillColor(gl2d::Color(255, 0, 0));
	canvas.fillRect(50, 50, 60, 60);
	canvas.clearRect(60, 60, 20, 20);
	flush(window);
	pixelIs("cleared sub-region", 70, 70, h, 0, 0, 0);
	pixelIs("fill surviving around it", 52, 52, h, 255, 0, 0);

	std::printf("path fill (triangle, convex):\n");
	window.clear(gl2d::Color(0, 0, 0));
	canvas.beginPath();
	canvas.moveTo(50, 150);
	canvas.lineTo(110, 150);
	canvas.lineTo(80, 90);
	canvas.closePath();
	canvas.setFillColor(gl2d::Color(0, 200, 0));
	canvas.fill();
	flush(window);
	pixelIs("inside the triangle", 80, 130, h, 0, 200, 0);
	pixelIs("outside the triangle", 55, 95, h, 0, 0, 0);

	std::printf("path stroke (single segment):\n");
	window.clear(gl2d::Color(0, 0, 0));
	canvas.beginPath();
	canvas.moveTo(30, 190);
	canvas.lineTo(190, 190);
	canvas.setStrokeColor(gl2d::Color(0, 0, 255));
	canvas.setLineWidth(8);
	canvas.stroke();
	flush(window);
	pixelIs("on the line", 110, 190, h, 0, 0, 255);
	pixelIs("still within half the line width", 110, 192, h, 0, 0, 255);
	pixelIs("past the line width", 110, 205, h, 0, 0, 0);

	std::printf("lineJoin/miterLimit defaults and accessors:\n");
	check("default lineJoin is Miter", canvas.getLineJoin() == gl2d::LineJoin::Miter);
	check("default miterLimit is 10", canvas.getMiterLimit() == 10.0f);
	canvas.setLineJoin(gl2d::LineJoin::Round);
	check("setLineJoin/getLineJoin round-trips", canvas.getLineJoin() == gl2d::LineJoin::Round);
	canvas.setMiterLimit(0.5f);
	check("setMiterLimit clamps below 1 up to 1", canvas.getMiterLimit() == 1.0f);
	canvas.setLineJoin(gl2d::LineJoin::Miter);
	canvas.setMiterLimit(10.0f);

	/* A sharp open "v", apex at (120, 120): the miter point (for a corner this sharp, ~46 degrees
	 * between the segments) lands at (120, 101), well past the round join's arc, which can't reach
	 * farther than halfWidth (12) from the apex; the bevel join is flat, cut off at y=112. The
	 * pixels checked below sit outside both segments' own quads (their near-apex edges stop short of
	 * the apex on this outer/convex side -- see buildStrokeVertices's documentation), so what shows
	 * there is exactly the join geometry under test; (122, 106) is picked with a comfortable margin
	 * from the miter triangle's own edges (unlike a point near (120, 101) itself, which sits close
	 * enough to a triangle edge that pixel-center sampling can go either way). */
	auto drawChevron = [&]() {
		canvas.beginPath();
		canvas.moveTo(70, 180);
		canvas.lineTo(120, 120);
		canvas.lineTo(170, 180);
		canvas.setStrokeColor(gl2d::Color(255, 255, 0));
		canvas.setLineWidth(24);
		canvas.stroke();
	};

	std::printf("stroke lineJoin (sharp outer corner of an open 'v' path):\n");
	window.clear(gl2d::Color(0, 0, 0));
	canvas.setLineJoin(gl2d::LineJoin::Miter);
	drawChevron();
	flush(window);
	pixelIs("miter: reaches near its point (120, 101)", 122, 106, h, 255, 255, 0);
	pixelIs("miter: also covers the round join's shorter reach", 120, 110, h, 255, 255, 0);

	window.clear(gl2d::Color(0, 0, 0));
	canvas.setLineJoin(gl2d::LineJoin::Round);
	drawChevron();
	flush(window);
	pixelIs("round: reaches its arc's midpoint", 120, 110, h, 255, 255, 0);
	pixelIs("round: does not reach the miter's point", 122, 104, h, 0, 0, 0);

	window.clear(gl2d::Color(0, 0, 0));
	canvas.setLineJoin(gl2d::LineJoin::Bevel);
	drawChevron();
	flush(window);
	pixelIs("bevel: cut off before the round join's reach", 120, 110, h, 0, 0, 0);
	pixelIs("bevel: cut off well before the miter's point", 122, 104, h, 0, 0, 0);

	std::printf("miterLimit falls a too-sharp miter back to bevel:\n");
	window.clear(gl2d::Color(0, 0, 0));
	canvas.setLineJoin(gl2d::LineJoin::Miter);
	canvas.setMiterLimit(1.2f);
	drawChevron();
	flush(window);
	pixelIs("low miterLimit: the miter point is beveled away", 122, 104, h, 0, 0, 0);
	canvas.setMiterLimit(10.0f);

	std::printf("lineCap (open endpoint, horizontal segment from x=30 to x=100, halfWidth=10):\n");
	check("default lineCap is Butt", canvas.getLineCap() == gl2d::LineCap::Butt);
	auto drawCappedSegment = [&]() {
		canvas.beginPath();
		canvas.moveTo(30, 200);
		canvas.lineTo(100, 200);
		canvas.setStrokeColor(gl2d::Color(255, 255, 255));
		canvas.setLineWidth(20);
		canvas.stroke();
	};

	window.clear(gl2d::Color(0, 0, 0));
	drawCappedSegment();
	flush(window);
	pixelIs("Butt: still colored on the segment body", 60, 200, h, 255, 255, 255);
	pixelIs("Butt: nothing past the flat endpoint", 105, 200, h, 0, 0, 0);
	pixelIs("Butt: nothing near where a square/round cap would reach", 108, 209, h, 0, 0, 0);

	canvas.setLineCap(gl2d::LineCap::Square);
	check("setLineCap/getLineCap round-trips", canvas.getLineCap() == gl2d::LineCap::Square);
	window.clear(gl2d::Color(0, 0, 0));
	drawCappedSegment();
	flush(window);
	pixelIs("Square: extension reaches 5px past the endpoint", 105, 200, h, 255, 255, 255);
	pixelIs("Square: extension also fills its rectangular corner", 108, 209, h, 255, 255, 255);
	pixelIs("Square: extension stops at halfWidth (10px) past the endpoint", 115, 200, h, 0, 0, 0);

	canvas.setLineCap(gl2d::LineCap::Round);
	window.clear(gl2d::Color(0, 0, 0));
	drawCappedSegment();
	flush(window);
	pixelIs("Round: arc reaches 5px past the endpoint, on the centerline", 105, 200, h, 255, 255, 255);
	pixelIs("Round: arc does not reach the square cap's corner (outside its radius)", 108, 209, h,
			0, 0, 0);
	pixelIs("Round: arc stops at halfWidth (10px) past the endpoint", 115, 200, h, 0, 0, 0);
	canvas.setLineCap(gl2d::LineCap::Butt);

	std::printf("quadraticCurveTo / bezierCurveTo (sampled into a polyline, not straight chords):\n");
	window.clear(gl2d::Color(0, 0, 0));
	canvas.beginPath();
	canvas.moveTo(30, 30);
	canvas.quadraticCurveTo(110, 90, 190, 30);
	canvas.setStrokeColor(gl2d::Color(255, 0, 0));
	canvas.setLineWidth(6);
	canvas.stroke();
	flush(window);
	pixelIs("quadratic curve's midpoint (bulges toward the control point)", 110, 60, h, 255, 0, 0);
	pixelIs("straight-line midpoint stays untouched", 110, 30, h, 0, 0, 0);

	window.clear(gl2d::Color(0, 0, 0));
	canvas.beginPath();
	canvas.moveTo(30, 120);
	canvas.bezierCurveTo(30, 180, 190, 180, 190, 120);
	canvas.setStrokeColor(gl2d::Color(0, 255, 0));
	canvas.setLineWidth(6);
	canvas.stroke();
	flush(window);
	pixelIs("cubic curve's midpoint (bulges toward both control points)", 110, 165, h, 0, 255, 0);
	pixelIs("straight-line midpoint stays untouched", 110, 120, h, 0, 0, 0);

	window.clear(gl2d::Color(0, 0, 0));
	canvas.beginPath();
	canvas.quadraticCurveTo(999, 999, 50, 200);
	canvas.lineTo(90, 200);
	canvas.setStrokeColor(gl2d::Color(0, 0, 255));
	canvas.setLineWidth(6);
	canvas.stroke();
	flush(window);
	pixelIs("curve with no current point behaves as moveTo(x, y)", 70, 200, h, 0, 0, 255);

	std::printf("arc + fill (approximates a circle):\n");
	window.clear(gl2d::Color(0, 0, 0));
	canvas.beginPath();
	canvas.arc(100, 100, 40, 0.0f, 2.0f * gl2d::PI);
	canvas.setFillColor(gl2d::Color(200, 100, 0));
	canvas.fill();
	flush(window);
	pixelIs("center", 100, 100, h, 200, 100, 0);
	pixelIs("just inside the radius", 100, 65, h, 200, 100, 0);
	pixelIs("just outside the radius", 100, 55, h, 0, 0, 0);

	/* An "L" (a top bar spanning x=[50,150] y=[50,90], plus a vertical bar spanning x=[50,90]
	 * y=[50,150]): the notch at (120, 120) sits in the bounding box's remaining corner, outside both
	 * bars. A fan triangulated from the first point (50, 50) would draw a triangle straight across
	 * that notch to points (150, 90) and (90, 90) or (90, 150), filling it solid -- exactly the bug
	 * this shape is built to catch. */
	std::printf("path fill (concave 'L', ear-clipped rather than fan-triangulated):\n");
	window.clear(gl2d::Color(0, 0, 0));
	canvas.beginPath();
	canvas.moveTo(50, 50);
	canvas.lineTo(150, 50);
	canvas.lineTo(150, 90);
	canvas.lineTo(90, 90);
	canvas.lineTo(90, 150);
	canvas.lineTo(50, 150);
	canvas.closePath();
	canvas.setFillColor(gl2d::Color(180, 0, 220));
	canvas.fill();
	flush(window);
	pixelIs("inside the top bar", 120, 70, h, 180, 0, 220);
	pixelIs("inside the vertical bar", 70, 120, h, 180, 0, 220);
	pixelIs("the notch stays empty (outside the L)", 120, 120, h, 0, 0, 0);

	/* A square (x/y in [40, 200]) with a smaller square subpath (x/y in [90, 150]) nested inside it,
	 * every corner listed in the same top-left/top-right/bottom-right/bottom-left order for both --
	 * so the inner one winds the *same* direction as the outer one. */
	auto drawNestedSquares = [&](bool innerReversed) {
		canvas.beginPath();
		canvas.moveTo(40, 40);
		canvas.lineTo(200, 40);
		canvas.lineTo(200, 200);
		canvas.lineTo(40, 200);
		canvas.closePath();
		if (innerReversed) {
			canvas.moveTo(90, 90);
			canvas.lineTo(90, 150);
			canvas.lineTo(150, 150);
			canvas.lineTo(150, 90);
		} else {
			canvas.moveTo(90, 90);
			canvas.lineTo(150, 90);
			canvas.lineTo(150, 150);
			canvas.lineTo(90, 150);
		}
		canvas.closePath();
		canvas.setFillColor(gl2d::Color(0, 200, 160));
	};

	std::printf("fill rule (default NonZero, hole wound the same direction as its parent):\n");
	window.clear(gl2d::Color(0, 0, 0));
	drawNestedSquares(false);
	canvas.fill();
	flush(window);
	pixelIs("outer region filled", 55, 55, h, 0, 200, 160);
	pixelIs("NonZero: same-winding nesting adds fill instead of cutting a hole", 120, 120, h, 0, 200,
			160);

	std::printf("fill rule (EvenOdd, same nesting: parity alone cuts the hole):\n");
	window.clear(gl2d::Color(0, 0, 0));
	drawNestedSquares(false);
	canvas.fill(gl2d::FillRule::EvenOdd);
	flush(window);
	pixelIs("outer region still filled", 55, 55, h, 0, 200, 160);
	pixelIs("EvenOdd: nested subpath cuts a hole regardless of winding", 120, 120, h, 0, 0, 0);

	std::printf("fill rule (default NonZero, hole wound the opposite direction -- the real API's "
			"usual donut idiom):\n");
	window.clear(gl2d::Color(0, 0, 0));
	drawNestedSquares(true);
	canvas.fill();
	flush(window);
	pixelIs("outer region still filled", 55, 55, h, 0, 200, 160);
	pixelIs("NonZero: opposite-winding nesting cuts a hole", 120, 120, h, 0, 0, 0);

	/* Two circular holes in one outer circle, both centered on the outer circle's own horizontal
	 * centerline -- holeA (listed first) on the right, holeB (listed second) on the left, exactly
	 * the configuration examples/canvasfillrules's two-orbiting-holes panel hits once an orbit (both
	 * holes level with the outer circle's own `arc` start point). Before triangulatePolygonWithHoles
	 * started bridging holes in ascending-leftmost-X order, holeA's bridge search -- computed before
	 * holeB exists in the ring at all -- stretched straight across to the true outer boundary,
	 * passing directly through where holeB was about to be spliced in and corrupting the ring; ear
	 * clipping doesn't fail loudly on that (it isn't looking for a simple, non-self-intersecting
	 * ring, just convex, unobstructed triangles), it clips wrong ones. Reproduces reliably only with
	 * enough boundary vertices for the corrupted region to actually get ear-clipped into something
	 * visibly wrong -- a 4-point square hole's sparse geometry didn't discriminate here, an
	 * arc()-sampled circle's ~90 points does. */
	std::printf("fill rule (two circular holes level with the outer circle's own arc start point):\n");
	window.clear(gl2d::Color(0, 0, 0));
	canvas.beginPath();
	canvas.arc(120, 120, 78, 0.0f, 2.0f * gl2d::PI);
	canvas.moveTo(176, 120);
	canvas.arc(156, 120, 20.0f, 0.0f, 2.0f * gl2d::PI, true);
	canvas.moveTo(104, 120);
	canvas.arc(84, 120, 20.0f, 0.0f, 2.0f * gl2d::PI, true);
	canvas.setFillColor(gl2d::Color(255, 210, 60));
	canvas.fill();
	flush(window);
	pixelIs("outer region, away from both holes", 120, 50, h, 255, 210, 60);
	pixelIs("holeA (first-listed, right) is cut", 156, 120, h, 0, 0, 0);
	pixelIs("holeB (second-listed, left) is cut", 84, 120, h, 0, 0, 0);
	pixelIs("just above the gap between the holes, not torn open by a stray bridge", 120, 90, h, 255,
			210, 60);
	pixelIs("just below the gap between the holes, not torn open by a stray bridge", 120, 150, h, 255,
			210, 60);

	std::printf("transform stack (translate/rotate/save/restore):\n");
	window.clear(gl2d::Color(0, 0, 0));
	canvas.save();
	canvas.translate(100, 100);
	/* A half turn is the same matrix under either rotation-direction convention, so this
	 * discriminates "rotation applied at all" without depending on its sign. */
	canvas.rotate(gl2d::PI);
	canvas.setFillColor(gl2d::Color(255, 0, 255));
	canvas.fillRect(0, 0, 20, 20);
	canvas.restore();
	canvas.setFillColor(gl2d::Color(0, 255, 255));
	canvas.fillRect(0, 0, 10, 10);
	flush(window);
	pixelIs("rect rotated into the opposite quadrant", 90, 90, h, 255, 0, 255);
	pixelIs("not left at its unrotated position", 110, 110, h, 0, 0, 0);
	pixelIs("restore() reset the transform", 5, 5, h, 0, 255, 255);

	std::printf("globalAlpha:\n");
	window.clear(gl2d::Color(0, 0, 0));
	canvas.resetTransform();
	canvas.setGlobalAlpha(0.5f);
	canvas.setFillColor(gl2d::Color(255, 255, 255));
	canvas.fillRect(50, 50, 40, 40);
	canvas.setGlobalAlpha(1.0f);
	flush(window);
	unsigned char p[4] = {0,0,0,0};
	glReadPixels(70, h - 70, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, p);
	check("half-opaque white over black blends to mid-grey", p[0] > 120 && p[0] < 136);

	std::printf("globalCompositeOperation:\n");
	check("default globalCompositeOperation is SourceOver",
			canvas.getGlobalCompositeOperation() == gl2d::CompositeOperation::SourceOver);
	canvas.setGlobalCompositeOperation(gl2d::CompositeOperation::Screen);
	check("setGlobalCompositeOperation/getGlobalCompositeOperation round-trips",
			canvas.getGlobalCompositeOperation() == gl2d::CompositeOperation::Screen);
	canvas.setGlobalCompositeOperation(gl2d::CompositeOperation::SourceOver);

	/* Copy = BlendMode::NONE (One, Zero): the destination factor is dropped outright, so the drawn
	 * color lands exactly as given -- unlike SourceOver, which would blend a half-alpha white down
	 * to mid-grey over the red background, the same way the globalAlpha check just above does. */
	window.clear(gl2d::Color(255, 0, 0));
	canvas.setGlobalAlpha(0.5f);
	canvas.setGlobalCompositeOperation(gl2d::CompositeOperation::Copy);
	canvas.setFillColor(gl2d::Color(255, 255, 255));
	canvas.fillRect(50, 50, 40, 40);
	canvas.setGlobalAlpha(1.0f);
	canvas.setGlobalCompositeOperation(gl2d::CompositeOperation::SourceOver);
	flush(window);
	pixelIs("Copy: half-alpha color still lands opaque, ignoring the background", 70, 70, h, 255, 255, 255);

	/* Lighter = BlendMode::ADD (SrcAlpha, One): the background survives underneath and gets added
	 * to rather than replaced, unlike SourceOver at alpha 1 which would hide it completely. */
	window.clear(gl2d::Color(50, 0, 0));
	canvas.setGlobalCompositeOperation(gl2d::CompositeOperation::Lighter);
	canvas.setFillColor(gl2d::Color(0, 100, 0));
	canvas.fillRect(50, 50, 40, 40);
	canvas.setGlobalCompositeOperation(gl2d::CompositeOperation::SourceOver);
	flush(window);
	pixelIs("Lighter: background's red channel bleeds through, added rather than replaced", 70, 70,
			h, 50, 100, 0);

	/* Multiply = BlendMode::MULTIPLY (DstColor, Zero): darkens toward the product of the two colors
	 * instead of replacing the background outright. */
	window.clear(gl2d::Color(200, 100, 50));
	canvas.setGlobalCompositeOperation(gl2d::CompositeOperation::Multiply);
	canvas.setFillColor(gl2d::Color(128, 128, 128));
	canvas.fillRect(50, 50, 40, 40);
	canvas.setGlobalCompositeOperation(gl2d::CompositeOperation::SourceOver);
	flush(window);
	{
		unsigned char m[4] = {0,0,0,0};
		glReadPixels(70, h - 70, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, m);
		check("Multiply: darkens toward the product of source and destination",
				m[0] < 150 && m[1] < 80 && m[2] < 40);
	}

	std::printf("multiple subpaths (Path2D-like: moveTo starts a new one, earlier ones survive):\n");
	window.clear(gl2d::Color(0, 0, 0));
	canvas.beginPath();
	canvas.moveTo(30, 30);
	canvas.lineTo(70, 30);
	canvas.lineTo(70, 70);
	canvas.lineTo(30, 70);
	canvas.closePath();
	canvas.moveTo(120, 30);
	canvas.lineTo(160, 30);
	canvas.lineTo(160, 70);
	canvas.lineTo(120, 70);
	canvas.closePath();
	canvas.setFillColor(gl2d::Color(255, 128, 0));
	canvas.fill();
	flush(window);
	pixelIs("first subpath filled", 50, 50, h, 255, 128, 0);
	pixelIs("second subpath filled", 140, 50, h, 255, 128, 0);
	pixelIs("gap between the two stays empty", 95, 50, h, 0, 0, 0);

	std::printf("multiple subpaths, stroked independently (each closes on its own):\n");
	window.clear(gl2d::Color(0, 0, 0));
	canvas.beginPath();
	canvas.moveTo(30, 120);
	canvas.lineTo(70, 120);
	canvas.lineTo(70, 160);
	canvas.lineTo(30, 160);
	canvas.closePath();
	canvas.moveTo(120, 120);
	canvas.lineTo(160, 120);
	canvas.lineTo(160, 160);
	canvas.lineTo(120, 160);
	/* Deliberately left open: no closePath(), so unlike the first subpath's rectangle -- closed a
	 * few lines above -- this one never gets a left edge connecting its last point back to its
	 * first. */
	canvas.setStrokeColor(gl2d::Color(0, 255, 255));
	canvas.setLineWidth(6);
	canvas.stroke();
	flush(window);
	pixelIs("first subpath's closing edge (left side)", 30, 140, h, 0, 255, 255);
	pixelIs("second subpath has no closing edge (left side)", 120, 140, h, 0, 0, 0);
	pixelIs("second subpath's top edge is still stroked", 140, 120, h, 0, 255, 255);

	std::printf("fillText / measureText:\n");
	auto font = std::make_shared<gl2d::Font>("assets/Roboto-Regular.ttf");
	check("font loaded", font->isValid());

	canvas.setFont(font);
	canvas.setCharacterSize(50.0f);
	canvas.setFillColor(gl2d::Color::WHITE);

	gl2d::Canvas::TextMetrics empty = canvas.measureText("");
	gl2d::Canvas::TextMetrics one = canvas.measureText("H");
	gl2d::Canvas::TextMetrics two = canvas.measureText("HH");
	check("measureText: empty string measures zero", empty.width == 0.0f);
	check("measureText: non-empty string measures positive", one.width > 0.0f);
	check("measureText: two characters measure wider than one", two.width > one.width);

	window.clear(gl2d::Color(0, 0, 0));
	canvas.fillText("Hi", 20.0f, 150.0f);
	flush(window);
	float textWidth = canvas.measureText("Hi").width;
	int right = 20 + static_cast<int>(textWidth);
	check("ink appears within the text's measured box", regionHasInk(15, 90, right + 5, 160, h, 0, 0, 0));
	float coverage = inkCoverageFraction(15, 90, right + 5, 160, h, 0, 0, 0);
	check("glyph box is cropped ink, not the whole atlas averaged down", coverage > 0.06f,
			" (looks like the whole atlas got crammed into the glyph's box)");
	check("no ink well to the left of the text", !regionHasInk(0, 90, 15, 160, h, 0, 0, 0));
	check("no ink well past the measured width", !regionHasInk(right + 20, 90, right + 60, 160, h, 0, 0, 0));
	check("no ink well above the line", !regionHasInk(15, 10, right + 5, 55, h, 0, 0, 0));

	window.clear(gl2d::Color(0, 0, 0));
	canvas.setGlobalAlpha(0.5f);
	canvas.fillText("Hi", 20.0f, 150.0f);
	canvas.setGlobalAlpha(1.0f);
	flush(window);
	int peak = maxRedInRegion(15, 90, right + 5, 160, h);
	check("globalAlpha blends fillText instead of drawing it opaque", peak > 60 && peak < 200,
			" (peak red channel outside expected range)");

	window.clear(gl2d::Color(0, 0, 0));
	gl2d::Canvas noFontCanvas(window);
	noFontCanvas.fillText("Hi", 20.0f, 150.0f);
	flush(window);
	check("fillText with no font set draws nothing", !regionHasInk(0, 0, 240, 240, h, 0, 0, 0));

	std::printf("textAlign / textBaseline:\n");
	check("default textAlign is Left", canvas.getTextAlign() == gl2d::TextAlign::Left);
	check("default textBaseline is Alphabetic",
			canvas.getTextBaseline() == gl2d::TextBaseline::Alphabetic);

	window.clear(gl2d::Color(0, 0, 0));
	canvas.setTextAlign(gl2d::TextAlign::Right);
	canvas.fillText("Hi", 200.0f, 150.0f);
	flush(window);
	check("textAlign Right: no ink past the anchor x",
			!regionHasInk(202, 90, 240, 160, h, 0, 0, 0));
	check("textAlign Right: ink appears left of the anchor, within the measured width",
			regionHasInk(200 - static_cast<int>(textWidth) - 3, 90, 198, 160, h, 0, 0, 0));

	window.clear(gl2d::Color(0, 0, 0));
	canvas.setTextAlign(gl2d::TextAlign::Center);
	canvas.fillText("Hi", 120.0f, 150.0f);
	flush(window);
	check("textAlign Center: no ink past half the measured width to either side",
			!regionHasInk(0, 90, 120 - static_cast<int>(textWidth) / 2 - 3, 160, h, 0, 0, 0)
					&& !regionHasInk(120 + static_cast<int>(textWidth) / 2 + 3, 90, 240, 160, h, 0, 0, 0));
	check("textAlign Center: ink still appears around the anchor", regionHasInk(105, 90, 135, 160, h, 0, 0, 0));
	canvas.setTextAlign(gl2d::TextAlign::Left);

	window.clear(gl2d::Color(0, 0, 0));
	canvas.setTextBaseline(gl2d::TextBaseline::Top);
	canvas.fillText("Hi", 20.0f, 60.0f);
	flush(window);
	check("textBaseline Top: no ink above the anchor y", !regionHasInk(15, 0, 100, 58, h, 0, 0, 0));
	check("textBaseline Top: ink appears at/below the anchor y", regionHasInk(15, 60, 100, 120, h, 0, 0, 0));

	window.clear(gl2d::Color(0, 0, 0));
	canvas.setTextBaseline(gl2d::TextBaseline::Bottom);
	canvas.fillText("Hi", 20.0f, 160.0f);
	flush(window);
	check("textBaseline Bottom: no ink below the anchor y", !regionHasInk(15, 162, 100, 240, h, 0, 0, 0));
	check("textBaseline Bottom: ink appears above the anchor y", regionHasInk(15, 90, 100, 160, h, 0, 0, 0));
	canvas.setTextBaseline(gl2d::TextBaseline::Alphabetic);

	std::printf("strokeText:\n");
	/* Reuses the exact box the fillText block above proved empty ("no ink well to the left of the
	 * text", regionHasInk(0, 90, 15, 160, ...) == false for a plain, unstroked "Hi") as the
	 * discriminator here: strokeText's dilation-by-offset-blit approximation (see Canvas.hpp) should
	 * push ink into that same box once the line width's half-width reaches past the glyph's own left
	 * bearing, and should not at a line width too thin to reach it. */
	canvas.setStrokeColor(gl2d::Color::WHITE);

	window.clear(gl2d::Color(0, 0, 0));
	canvas.setLineWidth(20.0f);
	canvas.strokeText("Hi", 20.0f, 150.0f);
	flush(window);
	check("strokeText at a wide line width dilates ink left of fillText's own footprint",
			regionHasInk(0, 90, 15, 160, h, 0, 0, 0));

	window.clear(gl2d::Color(0, 0, 0));
	canvas.setLineWidth(1.0f);
	canvas.strokeText("Hi", 20.0f, 150.0f);
	flush(window);
	check("strokeText at a thin line width still stays within fillText's own footprint",
			!regionHasInk(0, 90, 15, 160, h, 0, 0, 0));
	check("strokeText at a thin line width still draws something",
			regionHasInk(15, 90, right + 5, 160, h, 0, 0, 0));

	window.clear(gl2d::Color(0, 0, 0));
	canvas.setLineWidth(0.0f);
	canvas.strokeText("Hi", 20.0f, 150.0f);
	flush(window);
	check("strokeText with lineWidth 0 draws nothing", !regionHasInk(0, 0, 240, 240, h, 0, 0, 0));

	window.clear(gl2d::Color(0, 0, 0));
	canvas.setLineWidth(20.0f);
	noFontCanvas.strokeText("Hi", 20.0f, 150.0f);
	flush(window);
	check("strokeText with no font set draws nothing", !regionHasInk(0, 0, 240, 240, h, 0, 0, 0));

	canvas.setLineWidth(1.0f);
	canvas.setStrokeColor(gl2d::Color::BLACK);

	std::printf("drawImage:\n");
	auto texture = std::make_shared<gl2d::Texture2D>(2, 2, gl2d::Texture2D::Format::RGBA);
	texture->setSmooth(false);
	uint8_t texels[16] = {
			255, 0, 0, 255,    0, 255, 0, 255,
			0, 0, 255, 255,    255, 255, 0, 255,
	};
	texture->setData(texels, sizeof(texels));

	window.clear(gl2d::Color(0, 0, 0));
	canvas.drawImage(texture, 50, 50, 40, 40);
	canvas.drawImage(texture, 1, 0, 1, 1, 120, 50, 20, 20);
	flush(window);
	pixelIs("whole image, top-left texel", 60, 60, h, 255, 0, 0);
	pixelIs("whole image, bottom-right texel", 80, 80, h, 255, 255, 0);
	pixelIs("sub-rectangle draw", 130, 60, h, 0, 255, 0);

	std::printf("gradients:\n");
	window.clear(gl2d::Color(0, 0, 0));
	{
		auto gradient = canvas.createLinearGradient(20, 0, 220, 0);
		gradient->addColorStop(0.0f, gl2d::Color(255, 0, 0));
		gradient->addColorStop(1.0f, gl2d::Color(0, 0, 255));
		canvas.setFillGradient(gradient);
		canvas.fillRect(20, 20, 200, 40);
	}
	flush(window);
	{
		unsigned char startEnd[4] = {0, 0, 0, 0};
		unsigned char endEnd[4] = {0, 0, 0, 0};
		glReadPixels(21, h - 40, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, startEnd);
		glReadPixels(219, h - 40, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, endEnd);
		check("linear gradient: near the start reads close to the first stop",
				startEnd[0] > 245 && startEnd[2] < 10);
		check("linear gradient: near the end reads close to the last stop",
				endEnd[2] > 245 && endEnd[0] < 10);
	}
	{
		unsigned char left[4] = {0, 0, 0, 0};
		unsigned char mid[4] = {0, 0, 0, 0};
		unsigned char right[4] = {0, 0, 0, 0};
		glReadPixels(30, h - 40, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, left);
		glReadPixels(120, h - 40, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, mid);
		glReadPixels(210, h - 40, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, right);
		check("linear gradient: red channel decreases left to right", left[0] > mid[0] && mid[0] > right[0]);
		check("linear gradient: blue channel increases left to right", left[2] < mid[2] && mid[2] < right[2]);
	}

	std::printf("gradients (setFillColor clears a gradient, back to flat):\n");
	window.clear(gl2d::Color(0, 0, 0));
	canvas.setFillColor(gl2d::Color(0, 200, 0));
	canvas.fillRect(20, 20, 200, 40);
	flush(window);
	check("getFillGradient is empty again", !canvas.getFillGradient());
	pixelIs("flat color fill after clearing the gradient", 120, 40, h, 0, 200, 0);

	std::printf("gradients (radial, centered):\n");
	window.clear(gl2d::Color(0, 0, 0));
	{
		auto gradient = canvas.createRadialGradient(100, 100, 0, 100, 100, 60);
		gradient->addColorStop(0.0f, gl2d::Color(255, 255, 255));
		gradient->addColorStop(1.0f, gl2d::Color(0, 0, 0));
		canvas.beginPath();
		canvas.arc(100, 100, 60, 0.0f, 2.0f * gl2d::PI);
		canvas.setFillGradient(gradient);
		canvas.fill();
	}
	flush(window);
	{
		unsigned char center[4] = {0, 0, 0, 0};
		unsigned char edge[4] = {0, 0, 0, 0};
		glReadPixels(100, h - 100, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, center);
		glReadPixels(100, h - 145, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, edge);
		check("radial gradient: brighter at the center than near the rim", center[0] > edge[0]);
	}

	std::printf("gradients (stroke):\n");
	window.clear(gl2d::Color(0, 0, 0));
	{
		auto gradient = canvas.createLinearGradient(20, 0, 220, 0);
		gradient->addColorStop(0.0f, gl2d::Color(255, 0, 0));
		gradient->addColorStop(1.0f, gl2d::Color(0, 0, 255));
		canvas.beginPath();
		canvas.moveTo(20, 120);
		canvas.lineTo(220, 120);
		canvas.setLineWidth(8);
		canvas.setStrokeGradient(gradient);
		canvas.stroke();
	}
	flush(window);
	{
		unsigned char left[4] = {0, 0, 0, 0};
		unsigned char right[4] = {0, 0, 0, 0};
		glReadPixels(25, h - 120, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, left);
		glReadPixels(215, h - 120, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, right);
		check("stroke gradient: left end reads the first stop", left[0] > 200 && left[2] < 60);
		check("stroke gradient: right end reads the last stop", right[2] > 200 && right[0] < 60);
	}
	canvas.setStrokeGradient(nullptr);

	std::printf("patterns (batched drawQuad path, antialiasing off):\n");
	canvas.setAntialiasing(false);
	window.clear(gl2d::Color(0, 0, 0));
	{
		auto pattern = canvas.createPattern(texture, gl2d::PatternRepetition::Repeat);
		canvas.setFillPattern(pattern);
		canvas.fillRect(20, 20, 8, 8);
	}
	flush(window);
	check("getFillPattern is set", static_cast<bool>(canvas.getFillPattern()));
	check("setFillPattern cleared the gradient", !canvas.getFillGradient());
	/* texture is the 2x2 RGBA swatch from the drawImage section above (red/green top row, blue/
	 * yellow bottom row), sampled with GL_NEAREST -- CanvasPattern::texCoordAt is unrelated to the
	 * shape's own origin, tiling from *world* (0, 0), so these only land on exact texel centers
	 * because 20 (the rect's origin) happens to be a multiple of the texture's 2-unit tile size. */
	pixelIs("pattern fill: tile (0,0) red", 20, 21, h, 255, 0, 0);
	pixelIs("pattern fill: tile (1,0) green", 21, 21, h, 0, 255, 0);
	pixelIs("pattern fill: tile (0,1) blue", 20, 22, h, 0, 0, 255);
	pixelIs("pattern fill: tile (1,1) yellow", 21, 22, h, 255, 255, 0);
	pixelIs("pattern fill: repeats into a second tile", 22, 21, h, 255, 0, 0);
	canvas.setAntialiasing(true);

	std::printf("patterns (feathered/vertex path, antialiasing on):\n");
	window.clear(gl2d::Color(0, 0, 0));
	{
		auto pattern = canvas.createPattern(texture, gl2d::PatternRepetition::Repeat);
		canvas.setFillPattern(pattern);
		canvas.fillRect(20, 20, 8, 8);
	}
	flush(window);
	pixelIs("antialiased pattern fill: tile (0,0) red", 20, 21, h, 255, 0, 0);
	pixelIs("antialiased pattern fill: tile (1,0) green", 21, 21, h, 0, 255, 0);

	std::printf("patterns (setFillColor clears a pattern, back to flat):\n");
	window.clear(gl2d::Color(0, 0, 0));
	canvas.setFillColor(gl2d::Color(0, 200, 0));
	canvas.fillRect(20, 20, 200, 40);
	flush(window);
	check("getFillPattern is empty again", !canvas.getFillPattern());
	pixelIs("flat color fill after clearing the pattern", 120, 40, h, 0, 200, 0);

	std::printf("patterns (fill(), triangulated path rather than fillRect's quad):\n");
	window.clear(gl2d::Color(0, 0, 0));
	{
		auto pattern = canvas.createPattern(texture, gl2d::PatternRepetition::Repeat);
		canvas.beginPath();
		canvas.moveTo(20, 20);
		canvas.lineTo(28, 20);
		canvas.lineTo(28, 28);
		canvas.lineTo(20, 28);
		canvas.closePath();
		canvas.setFillPattern(pattern);
		canvas.fill();
	}
	flush(window);
	pixelIs("fill() pattern: tile (0,0) red", 20, 21, h, 255, 0, 0);
	pixelIs("fill() pattern: tile (1,0) green", 21, 21, h, 0, 255, 0);
	canvas.setFillPattern(nullptr);

	std::printf("patterns (stroke):\n");
	window.clear(gl2d::Color(0, 0, 0));
	{
		auto pattern = canvas.createPattern(texture, gl2d::PatternRepetition::Repeat);
		canvas.beginPath();
		canvas.moveTo(20, 120);
		canvas.lineTo(220, 120);
		canvas.setLineWidth(8);
		canvas.setStrokePattern(pattern);
		canvas.stroke();
	}
	flush(window);
	check("getStrokePattern is set", static_cast<bool>(canvas.getStrokePattern()));
	check("setStrokePattern cleared the gradient", !canvas.getStrokeGradient());
	check("stroke pattern: ink drawn along the line", regionHasInk(20, 117, 220, 124, h, 0, 0, 0));
	check("stroke pattern: no ink above the line", !regionHasInk(20, 100, 220, 114, h, 0, 0, 0));
	canvas.setStrokePattern(nullptr);

	std::printf("patterns (repetition is applied in the shader, not through the texture's wrap mode):\n");
	{
		/* A texture is shared with whatever else draws it, so creating a pattern must leave its wrap
		 * mode alone whatever the repetition. */
		bool wasRepeated = texture->isRepeated();
		canvas.createPattern(texture, gl2d::PatternRepetition::Repeat);
		check("Repeat leaves the texture's wrap mode alone", texture->isRepeated() == wasRepeated);
		canvas.createPattern(texture, gl2d::PatternRepetition::NoRepeat);
		check("NoRepeat leaves the texture's wrap mode alone", texture->isRepeated() == wasRepeated);
		canvas.createPattern(texture, gl2d::PatternRepetition::RepeatX);
		check("RepeatX leaves the texture's wrap mode alone", texture->isRepeated() == wasRepeated);
		canvas.createPattern(texture, gl2d::PatternRepetition::RepeatY);
		check("RepeatY leaves the texture's wrap mode alone", texture->isRepeated() == wasRepeated);
	}

	std::printf("patterns (invalid texture is a no-op, like drawImage):\n");
	window.clear(gl2d::Color(10, 10, 10));
	{
		auto invalidPattern = canvas.createPattern(nullptr, gl2d::PatternRepetition::Repeat);
		canvas.setFillPattern(invalidPattern);
		canvas.fillRect(20, 20, 40, 40);
	}
	flush(window);
	pixelIs("invalid pattern fill draws nothing", 40, 40, h, 10, 10, 10);
	canvas.setFillPattern(nullptr);

	std::printf("globalCompositeOperation honours globalAlpha (premultiplied source):\n");
	/* Multiply and Screen have no SrcAlpha blend factor to spare -- it is already spent on DstColor
	 * / OneMinusDstColor -- so unless the source RGB reaches the blender already multiplied by its
	 * own alpha, globalAlpha is simply dropped and the draw lands at full strength. Both expected
	 * values below are the real API's own compositing formula, not this engine's:
	 * Multiply: (1 - a) * Cb + a * Cs * Cb; Screen: (1 - a) * Cb + a * (Cs + Cb - Cs * Cb). */
	window.clear(gl2d::Color(200, 200, 200));
	canvas.setGlobalAlpha(0.0f);
	canvas.setGlobalCompositeOperation(gl2d::CompositeOperation::Multiply);
	canvas.setFillColor(gl2d::Color(0, 0, 0));
	canvas.fillRect(40, 40, 60, 60);
	flush(window);
	pixelNear("Multiply at globalAlpha 0 leaves the destination alone", 70, 70, h, 200, 200, 200, 3);

	window.clear(gl2d::Color(200, 200, 200));
	canvas.setGlobalAlpha(0.5f);
	canvas.fillRect(40, 40, 60, 60);
	flush(window);
	pixelNear("Multiply at globalAlpha 0.5 darkens halfway", 70, 70, h, 100, 100, 100, 4);

	window.clear(gl2d::Color(60, 60, 60));
	canvas.setGlobalAlpha(0.0f);
	canvas.setGlobalCompositeOperation(gl2d::CompositeOperation::Screen);
	canvas.setFillColor(gl2d::Color(255, 255, 255));
	canvas.fillRect(40, 40, 60, 60);
	flush(window);
	pixelNear("Screen at globalAlpha 0 leaves the destination alone", 70, 70, h, 60, 60, 60, 3);

	window.clear(gl2d::Color(60, 60, 60));
	canvas.setGlobalAlpha(0.5f);
	canvas.fillRect(40, 40, 60, 60);
	flush(window);
	pixelNear("Screen at globalAlpha 0.5 lightens halfway", 70, 70, h, 157, 157, 157, 4);

	canvas.setGlobalAlpha(1.0f);
	canvas.setGlobalCompositeOperation(gl2d::CompositeOperation::SourceOver);

	std::printf("rect()/closePath() finish their subpath (a following lineTo starts a new one):\n");
	/* The real API's rect() and closePath() both leave a *new* subpath open at the closed one's
	 * first point. Appending to the closed subpath instead turns this rectangle into a pentagon:
	 * its left edge disappears (replaced by a run to the lineTo point) and a spurious diagonal
	 * appears where the pentagon closes back up. Both are checked, plus that the lineTo still
	 * draws its own segment. */
	window.clear(gl2d::Color(0, 0, 0));
	canvas.setStrokeColor(gl2d::Color(0, 255, 255));
	canvas.setLineWidth(4);
	canvas.beginPath();
	canvas.rect(40, 40, 60, 60);
	canvas.lineTo(200, 200);
	canvas.stroke();
	flush(window);
	pixelIs("the rectangle keeps its left edge", 40, 70, h, 0, 255, 255);
	pixelIs("no spurious diagonal from the rect's bottom-left corner", 120, 150, h, 0, 0, 0);
	pixelIs("the lineTo segment is drawn, from the rect's first point", 120, 120, h, 0, 255, 255);

	std::printf("antialiasing feather direction on a concave contour (winding, not centroid):\n");
	/* A 'U' whose arithmetic vertex centroid (100, 95) falls inside the notch, i.e. outside the
	 * polygon: a centroid-based outward test inverts the normal of every edge bordering that notch,
	 * so the feather lands on top of the fill instead of outside it. Invisible in an opaque color
	 * (same color over same color), so this fills at globalAlpha 0.5 and reads the interior *next
	 * to* the notch wall at x = 60: a misdirected feather brightens a band there well past the
	 * uniform interior value, while the correct one extrudes into the notch instead. */
	window.clear(gl2d::Color(0, 0, 0));
	canvas.setGlobalAlpha(0.5f);
	canvas.setFillColor(gl2d::Color(255, 255, 255));
	canvas.beginPath();
	canvas.moveTo(40, 40);
	canvas.lineTo(60, 40);
	canvas.lineTo(60, 140);
	canvas.lineTo(140, 140);
	canvas.lineTo(140, 40);
	canvas.lineTo(160, 40);
	canvas.lineTo(160, 160);
	canvas.lineTo(40, 160);
	canvas.closePath();
	canvas.fill();
	flush(window);
	pixelNear("the U's left bar fills at half opacity", 48, 100, h, 127, 127, 127, 6);
	pixelIs("the notch stays empty", 100, 100, h, 0, 0, 0);
	{
		int brightest = maxRedInRegion(56, 80, 60, 120, h);
		check("no feather band inside the fill along the notch wall", brightest < 140,
				" (interior brightened by an inward-extruded feather)");
	}
	canvas.setGlobalAlpha(1.0f);

	std::printf("strokeRect honours lineJoin (not a forced square corner):\n");
	/* strokeRect used to decompose into four border quads whose outer corners are square whatever
	 * lineJoin says -- a Miter result, and only correct while a Miter is what was asked for. The
	 * probe sits 12.7px diagonally from the corner (60, 60): inside the square corner a Miter
	 * produces, and well outside the 10px arc a Round join produces, feather included. */
	window.clear(gl2d::Color(0, 0, 0));
	canvas.setStrokeColor(gl2d::Color(255, 0, 0));
	canvas.setLineWidth(20);
	canvas.setLineJoin(gl2d::LineJoin::Miter);
	canvas.strokeRect(60, 60, 80, 80);
	flush(window);
	pixelIs("Miter: the outer corner reaches the miter point", 51, 51, h, 255, 0, 0);

	window.clear(gl2d::Color(0, 0, 0));
	canvas.setLineJoin(gl2d::LineJoin::Round);
	canvas.strokeRect(60, 60, 80, 80);
	flush(window);
	pixelIs("Round: the outer corner is rounded away", 51, 51, h, 0, 0, 0);
	pixelIs("Round: the corner is still filled within its arc", 56, 56, h, 255, 0, 0);
	pixelIs("Round: the edges themselves are unaffected", 100, 60, h, 255, 0, 0);
	canvas.setLineJoin(gl2d::LineJoin::Miter);

	std::printf("an all-zero lineDash strokes solid (no pattern at all):\n");
	/* setLineDash({0, 0}) passes that setter's own validation -- nothing negative, nothing
	 * non-finite -- and used to be dashed like any other pattern: a walk cut into runs of zero
	 * length, which draws nothing whatsoever. The real API treats a pattern whose lengths sum to
	 * zero as no pattern, i.e. a solid line, while still returning it from getLineDash(). */
	window.clear(gl2d::Color(0, 0, 0));
	canvas.setStrokeColor(gl2d::Color(255, 0, 0));
	canvas.setLineWidth(6);
	canvas.setLineDash({ 0.0f, 0.0f });
	check("getLineDash still returns the pattern as set", canvas.getLineDash().size() == 2,
			" (the pattern should be stored, only ignored at stroke time)");
	canvas.beginPath();
	canvas.moveTo(40, 120);
	canvas.lineTo(200, 120);
	canvas.stroke();
	flush(window);
	pixelIs("stroke() draws the line rather than nothing", 60, 120, h, 255, 0, 0);
	pixelIs("and draws it solid all the way along", 180, 120, h, 255, 0, 0);

	window.clear(gl2d::Color(0, 0, 0));
	canvas.strokeRect(60, 60, 80, 80);
	flush(window);
	pixelIs("strokeRect() likewise", 100, 60, h, 255, 0, 0);
	canvas.setLineDash({});

	std::printf("lineWidth 0 draws nothing (not a feathered band):\n");
	/* A zero half-width collapses every segment quad to zero area, but not the two antialiasing
	 * feather bands along them: each starts at full alpha *on the centre line* and fades outward,
	 * so a zero-width stroke used to draw a ~2px blurred line -- at full strength exactly where
	 * the two bands begin. Reachable from an animation interpolating a width down through zero. */
	window.clear(gl2d::Color(0, 0, 0));
	canvas.setLineWidth(0);
	canvas.beginPath();
	canvas.moveTo(40, 120);
	canvas.lineTo(200, 120);
	canvas.stroke();
	flush(window);
	pixelIs("stroke() leaves the centre line untouched", 120, 120, h, 0, 0, 0);

	window.clear(gl2d::Color(0, 0, 0));
	canvas.strokeRect(60, 60, 80, 80);
	flush(window);
	pixelIs("strokeRect() draws nothing either", 100, 60, h, 0, 0, 0);

	window.clear(gl2d::Color(0, 0, 0));
	canvas.setLineWidth(6);
	canvas.beginPath();
	canvas.moveTo(40, 120);
	canvas.lineTo(200, 120);
	canvas.stroke();
	flush(window);
	pixelIs("a positive width still strokes (the guard stops there)", 120, 120, h, 255, 0, 0);

	std::printf("\n%s\n", fails == 0 ? "ALL PASS" : "TESTS FAILED");
	return fails == 0 ? 0 : 1;
}
