#include "gl2d/Gl2d.hpp"
#include <glad/gl.h>
#include <GLFW/glfw3.h>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <vector>

/* Written while applying the third code review (the uncommitted-changes review).
 *
 * 1. A Canvas pattern fill under Screen ignores a transparent-white texel, like drawImage does
 *    (the pattern shader honours u_PremultiplyTexels).
 * 2. A strokeRect with a sub-pixel dash pattern keeps the join at its start corner (the shortcut
 *    returns the subpath closed, not as an open polyline with two butt caps).
 * 3. A gradient stroke with translucent stops blends once per pixel: a corner is not darker than
 *    the straight part.
 * 4. BlendMode(SrcAlpha, OneMinusSrcAlpha) equals BlendMode::ALPHA.
 * 5. Destroying a RenderTexture of window A while window B is current leaves B current.
 * 6. A fresh RenderTexture's stencil buffer holds 0 everywhere. */

static int failures = 0;

static void check(const char* what, bool ok) {
	std::printf("  %-66s %s\n", what, ok ? "OK" : "FAIL");
	if (!ok) ++failures;
}

static void pixelAt(gl2d::RenderWindow& window, int x, int y, unsigned char out[4]) {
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
	gl2d::RenderWindow window(gl2d::WindowProps("CodeReviewPass3Fixes", 200, 200));

	if (!window.getNativeWindow()) {
		std::printf("SKIP: no OpenGL context available\n");
		return 77;
	}

	gl2d::Canvas canvas(window);

	std::printf("1. Pattern fill under a premultiplied composite operation:\n");
	{
		/* Texel 0: white, alpha 0. Texel 1: opaque white. One texel is one pixel at the origin. */
		auto texture = std::make_shared<gl2d::Texture2D>(2, 1);
		unsigned char texels[8] = { 255, 255, 255, 0, 255, 255, 255, 255 };
		texture->setData(texels, sizeof(texels));

		window.clear(gl2d::Color(100, 100, 100));
		canvas.save();
		canvas.setGlobalCompositeOperation(gl2d::CompositeOperation::Screen);
		canvas.setFillPattern(canvas.createPattern(texture, gl2d::PatternRepetition::Repeat));
		canvas.fillRect(0.0f, 0.0f, 100.0f, 50.0f);
		canvas.restore();

		expectPixel(window, "transparent white texel leaves the background", 20, 25, 100, 100, 100);
		expectPixel(window, "opaque white texel still applies", 21, 25, 255, 255, 255);
	}

	std::printf("2. Closed subpath under a sub-pixel dash keeps its start join:\n");
	window.clear(gl2d::Color(0, 0, 0));
	{
		canvas.save();
		canvas.setAntialiasing(false);
		canvas.setLineDash({ 0.001f });
		canvas.setStrokeColor(gl2d::Color(255, 255, 255));
		canvas.setLineWidth(20.0f);
		canvas.setLineJoin(gl2d::LineJoin::Miter);
		canvas.strokeRect(60.0f, 60.0f, 80.0f, 80.0f);
		canvas.restore();

		expectPixel(window, "the start corner's outer square is filled", 55, 55, 255, 255, 255);
		expectPixel(window, "the opposite corner is filled too", 145, 145, 255, 255, 255);
	}

	std::printf("3. Gradient stroke with translucent stops blends once:\n");
	window.clear(gl2d::Color(0, 0, 0));
	{
		auto gradient = canvas.createLinearGradient(0.0f, 0.0f, 200.0f, 0.0f);
		gradient->addColorStop(0.0f, gl2d::Color(255, 255, 255, 128));
		gradient->addColorStop(1.0f, gl2d::Color(255, 255, 255, 128));

		canvas.save();
		canvas.setAntialiasing(false);
		canvas.setStrokeGradient(gradient);
		canvas.setLineWidth(20.0f);
		canvas.setLineJoin(gl2d::LineJoin::Miter);
		canvas.beginPath();
		canvas.moveTo(20.0f, 150.0f);
		canvas.lineTo(20.0f, 60.0f);
		canvas.lineTo(160.0f, 60.0f);
		canvas.stroke();
		canvas.restore();

		unsigned char straight[4], corner[4];
		pixelAt(window, 100, 60, straight);
		pixelAt(window, 22, 62, corner);
		std::printf("  straight %d, corner %d\n", straight[0], corner[0]);
		check("the stroke is translucent", straight[0] > 100 && straight[0] < 160);
		check("corner matches the straight part", std::abs(corner[0] - straight[0]) <= 3);
	}

	std::printf("4. BlendMode(SrcAlpha, OneMinusSrcAlpha) is BlendMode::ALPHA:\n");
	check("equal", gl2d::BlendMode(gl2d::BlendMode::Factor::SrcAlpha,
			gl2d::BlendMode::Factor::OneMinusSrcAlpha) == gl2d::BlendMode::ALPHA);
	check("another pair keeps the same alpha factor as its color factor",
			gl2d::BlendMode(gl2d::BlendMode::Factor::One, gl2d::BlendMode::Factor::One).alphaSrcFactor
					== gl2d::BlendMode::Factor::One
			&& gl2d::BlendMode(gl2d::BlendMode::Factor::DstColor, gl2d::BlendMode::Factor::Zero)
					.alphaSrcFactor == gl2d::BlendMode::Factor::DstColor);

	std::printf("5. RenderTexture destruction keeps the current context:\n");
	{
		gl2d::RenderWindow other(gl2d::WindowProps("CodeReviewPass3Fixes (second)", 64, 64));
		check("second window created", other.getNativeWindow() != nullptr);

		if (other.getNativeWindow()) {
			window.clear(gl2d::Color(0, 0, 0)); /* window is current again */
			{
				gl2d::RenderTexture target(16, 16);
				check("render texture created on the first window", target.isValid());
				other.clear(gl2d::Color(0, 0, 0)); /* the second one is current when it dies */
				check("second window is current before destruction",
						glfwGetCurrentContext() == other.getNativeWindow());
			}
			check("second window still current after destruction",
					glfwGetCurrentContext() == other.getNativeWindow());
			window.clear(gl2d::Color(0, 0, 0));
		}
	}

	std::printf("6. A fresh RenderTexture's stencil is zero:\n");
	{
		window.clear(gl2d::Color(0, 0, 0));
		gl2d::RenderTexture target(16, 16);
		check("render texture created", target.isValid());
		window.setRenderTarget(target);

		std::vector<unsigned char> stencil(16 * 16, 0xAB);
		glReadPixels(0, 0, 16, 16, GL_STENCIL_INDEX, GL_UNSIGNED_BYTE, stencil.data());
		bool allZero = true;
		for (unsigned char value : stencil) {
			allZero = allZero && value == 0;
		}
		check("every stencil value is 0", allZero);
		window.setRenderTarget();
	}

	std::printf("\n%s\n", failures == 0 ? "ALL PASS" : "TESTS FAILED");
	return failures == 0 ? 0 : 1;
}
