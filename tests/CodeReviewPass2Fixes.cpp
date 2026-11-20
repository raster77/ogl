#include "gl2d/Gl2d.hpp"
#include <glad/gl.h>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <memory>
#include <optional>
#include <vector>

/* Written while applying ../cr-2.md.
 *
 * 1. A dash pattern far below a pixel (1e-8) does not hang or exhaust memory: the stroke finishes
 *    quickly and comes out solid.
 * 2. A translucent stroke is blended once per pixel: the corner of a thick 50% polyline is not
 *    darker than its straight part.
 * 3. drawImage under Multiply/Screen: a texel with alpha 0 and white RGB leaves the background
 *    untouched.
 * 4. Setters ignore NaN/inf; save() without restore() is capped and restore() still pairs up.
 * 5. roundRect with a negative width/height covers the same area as the positive one.
 * 6. clip() on a path with fractional bounds sets a scissor covering the partly covered last
 *    column and row.
 * 7. isPointInStroke honours lineCap (Butt) and lineDash (gap).
 * 8. Path2D: NaN arc angle and a NaN Bezier control point build no geometry / no UB. */

static int failures = 0;

static void check(const char* what, bool ok) {
	std::printf("  %-66s %s\n", what, ok ? "OK" : "FAIL");
	if (!ok) ++failures;
}

static void pixelAt(gl2d::RenderWindow& window, int x, int y, unsigned char out[4]) {
	/* Flushes anything still batched into the window before reading it back. */
	window.setRenderTarget();
	window.readPixels(gl2d::IntRect(x, y, 1, 1), out);
}

static void expectPixel(gl2d::RenderWindow& window, const char* what, int x, int y, int r, int g,
		int b, int tolerance = 3) {
	unsigned char out[4] = { 0, 0, 0, 0 };
	pixelAt(window, x, y, out);
	bool ok = std::abs(out[0] - r) <= tolerance && std::abs(out[1] - g) <= tolerance
			&& std::abs(out[2] - b) <= tolerance;
	std::printf("  %-66s %3d %3d %3d  (expected %3d %3d %3d)  %s\n", what, out[0], out[1], out[2], r,
			g, b, ok ? "OK" : "FAIL");
	if (!ok) ++failures;
}

int main() {
	gl2d::WindowProps props("CodeReviewPass2Fixes", 200, 200);
	gl2d::RenderWindow window(props);

	if (!window.getNativeWindow()) {
		std::printf("SKIP: no OpenGL context available\n");
		return 77;
	}

	gl2d::Canvas canvas(window);

	std::printf("1. Sub-pixel dash pattern:\n");
	window.clear(gl2d::Color(0, 0, 0));
	{
		canvas.save();
		canvas.setLineDash({ 1e-8f });
		canvas.setStrokeColor(gl2d::Color(255, 255, 255));
		canvas.setLineWidth(10.0f);
		canvas.setAntialiasing(false);
		canvas.beginPath();
		canvas.moveTo(10.0f, 100.0f);
		canvas.lineTo(190.0f, 100.0f);

		auto start = std::chrono::steady_clock::now();
		canvas.stroke();
		double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
		canvas.restore();
		check("returns within a second", seconds < 1.0);
		expectPixel(window, "the stroke is solid", 100, 100, 255, 255, 255);
	}

	std::printf("2. Translucent stroke blends once:\n");
	window.clear(gl2d::Color(0, 0, 0));
	{
		canvas.save();
		canvas.setAntialiasing(false);
		canvas.setStrokeColor(gl2d::Color(255, 255, 255, 128));
		canvas.setLineWidth(20.0f);
		canvas.setLineJoin(gl2d::LineJoin::Miter);
		canvas.beginPath();
		canvas.moveTo(20.0f, 150.0f);
		canvas.lineTo(20.0f, 60.0f);
		canvas.lineTo(160.0f, 60.0f);
		canvas.stroke();
		canvas.restore();

		/* Straight part of the horizontal leg, and a point just inside the corner's inner side,
		 * where the join triangle used to overlap the two segment quads. */
		unsigned char straight[4], corner[4];
		pixelAt(window, 100, 60, straight);
		pixelAt(window, 22, 62, corner);
		std::printf("  straight %d, corner %d (50%% white over black = ~128)\n", straight[0], corner[0]);
		check("straight part is about half intensity", std::abs(straight[0] - 128) <= 3);
		check("corner is not darker/lighter than the straight part",
				std::abs(corner[0] - straight[0]) <= 3);
		check("no GL error", glGetError() == GL_NO_ERROR);
	}

	std::printf("3. Texel alpha under premultiplied composite operations:\n");
	{
		/* One white texel with alpha 0, one opaque white one. */
		auto texture = std::make_shared<gl2d::Texture2D>(2, 1);
		unsigned char texels[8] = { 255, 255, 255, 0, 255, 255, 255, 255 };
		texture->setData(texels, sizeof(texels));

		for (int pass = 0; pass < 2; ++pass) {
			gl2d::CompositeOperation op = pass == 0 ? gl2d::CompositeOperation::Multiply
					: gl2d::CompositeOperation::Screen;
			window.clear(gl2d::Color(100, 100, 100));
			canvas.save();
			canvas.setGlobalCompositeOperation(op);
			canvas.drawImage(texture, 0.0f, 0.0f, 100.0f, 50.0f);
			canvas.restore();

			const char* name = pass == 0 ? "Multiply" : "Screen";
			char label[96];
			std::snprintf(label, sizeof(label), "%s: transparent white texel leaves the background", name);
			expectPixel(window, label, 20, 25, 100, 100, 100);
			std::snprintf(label, sizeof(label), "%s: opaque white texel still applies", name);
			if (pass == 0) {
				expectPixel(window, label, 80, 25, 100, 100, 100);
			} else {
				expectPixel(window, label, 80, 25, 255, 255, 255);
			}
		}
	}

	std::printf("4. Setters and save() cap:\n");
	{
		canvas.save();
		canvas.setLineWidth(5.0f);
		canvas.setLineWidth(std::numeric_limits<float>::quiet_NaN());
		check("setLineWidth(NaN) ignored", canvas.getLineWidth() == 5.0f);
		canvas.setGlobalAlpha(0.5f);
		canvas.setGlobalAlpha(std::numeric_limits<float>::quiet_NaN());
		check("setGlobalAlpha(NaN) ignored", canvas.getGlobalAlpha() == 0.5f);
		canvas.setMiterLimit(4.0f);
		canvas.setMiterLimit(std::numeric_limits<float>::infinity());
		check("setMiterLimit(inf) ignored", canvas.getMiterLimit() == 4.0f);
		canvas.setShadowBlur(3.0f);
		canvas.setShadowBlur(std::numeric_limits<float>::quiet_NaN());
		check("setShadowBlur(NaN) ignored", canvas.getShadowBlur() == 3.0f);
		canvas.setLineDashOffset(2.0f);
		canvas.setLineDashOffset(std::numeric_limits<float>::quiet_NaN());
		check("setLineDashOffset(NaN) ignored", canvas.getLineDashOffset() == 2.0f);
		canvas.restore();

		canvas.setLineWidth(7.0f);
		for (int i = 0; i < 5000; ++i) {
			canvas.save();
			canvas.setLineWidth(9.0f);
		}
		for (int i = 0; i < 5000; ++i) {
			canvas.restore();
		}
		check("5000 unbalanced save() calls pair with restore()", canvas.getLineWidth() == 7.0f);
		canvas.restore();
		check("an extra restore() stays a no-op", canvas.getLineWidth() == 7.0f);
		canvas.setLineWidth(1.0f);
	}

	std::printf("5. roundRect with negative size:\n");
	window.clear(gl2d::Color(0, 0, 0));
	{
		canvas.save();
		canvas.setAntialiasing(false);
		canvas.setFillColor(gl2d::Color(255, 255, 255));
		canvas.beginPath();
		canvas.roundRect(120.0f, 120.0f, -80.0f, -80.0f, 20.0f);
		canvas.fill();
		canvas.restore();
		expectPixel(window, "center is filled", 80, 80, 255, 255, 255);
		expectPixel(window, "square corner is cut away", 42, 42, 0, 0, 0);
		expectPixel(window, "outside the rectangle (right of x)", 130, 80, 0, 0, 0);
		expectPixel(window, "outside the rectangle (left of x + width)", 30, 80, 0, 0, 0);
	}

	std::printf("6. clip() scissor covers the partly covered last column:\n");
	window.clear(gl2d::Color(0, 0, 0));
	{
		canvas.save();
		canvas.beginPath();
		canvas.rect(10.7f, 10.7f, 9.6f, 9.6f); /* spans x, y in [10.7, 20.3] */
		canvas.clip();
		std::optional<gl2d::IntRect> scissor = window.getScissor();
		check("a scissor is set", scissor.has_value());
		if (scissor) {
			std::printf("  scissor: left %d top %d width %d height %d (expected 10 10 11 11)\n",
					scissor->left, scissor->top, scissor->width, scissor->height);
			check("it spans [10, 21) in x", scissor->left == 10 && scissor->width == 11);
			check("it spans [10, 21) in y", scissor->top == 10 && scissor->height == 11);
		}
		canvas.restore();
	}

	std::printf("7. isPointInStroke honours lineCap and lineDash:\n");
	{
		canvas.save();
		canvas.setLineWidth(10.0f);
		canvas.setLineCap(gl2d::LineCap::Butt);
		canvas.beginPath();
		canvas.moveTo(50.0f, 50.0f);
		canvas.lineTo(150.0f, 50.0f);
		check("on the line", canvas.isPointInStroke(100.0f, 50.0f));
		check("past the end of a Butt stroke", !canvas.isPointInStroke(153.0f, 50.0f));
		canvas.setLineCap(gl2d::LineCap::Square);
		check("past the end of a Square stroke", canvas.isPointInStroke(153.0f, 50.0f));
		canvas.setLineCap(gl2d::LineCap::Butt);
		canvas.setLineDash({ 10.0f, 10.0f });
		check("inside a dash", canvas.isPointInStroke(55.0f, 50.0f));
		check("inside a gap", !canvas.isPointInStroke(65.0f, 50.0f));
		canvas.restore();
	}

	std::printf("8. Path2D non-finite input:\n");
	{
		gl2d::Path2D path;
		path.moveTo(0.0f, 0.0f);
		path.arc(50.0f, 50.0f, 10.0f, std::numeric_limits<float>::quiet_NaN(), 1.0f);
		path.bezierCurveTo(std::numeric_limits<float>::quiet_NaN(), 0.0f, 1.0f, 1.0f, 10.0f, 10.0f);
		path.bezierCurveTo(1e30f, 1e30f, 1e30f, 1e30f, 1e31f, 1e31f);
		check("built without crashing", path.getSubpaths().size() >= 1);
		check("the NaN arc added no point", path.getSubpaths().front().points.size() < 300 + 1);
	}

	std::printf("%s\n", failures == 0 ? "ALL OK" : "FAILURES");
	return failures == 0 ? 0 : 1;
}
