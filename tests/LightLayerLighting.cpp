#include "gl2d/Gl2d.hpp"
#include <glad/gl.h>
#include <cstdio>
#include <cstdlib>

static int failures = 0;

/**
 * @brief Reads one pixel of the window's framebuffer, `x` pixels from the left on the vertical
 * middle row (so the bottom-up row order of glReadPixels makes no difference).
 *
 * Flushes the batch pending in the window first: the composite quad is batched, and only reaches
 * the framebuffer once something flushes it.
 */
static void readMiddleRow(gl2d::RenderWindow& window, int x, unsigned char (&out)[4]) {
	window.setRenderTarget();
	glBindFramebuffer(GL_FRAMEBUFFER, 0);
	glReadPixels(x, window.getHeight() / 2, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, out);
}

static void expectNear(const char* what, const unsigned char (&actual)[4], int r, int g, int b, int tolerance) {
	bool ok = std::abs(static_cast<int>(actual[0]) - r) <= tolerance
			&& std::abs(static_cast<int>(actual[1]) - g) <= tolerance
			&& std::abs(static_cast<int>(actual[2]) - b) <= tolerance;
	std::printf("  %-58s %3d %3d %3d  (expected %3d %3d %3d +/- %d)  %s\n", what,
			actual[0], actual[1], actual[2], r, g, b, tolerance, ok ? "OK" : "FAIL");
	if (!ok) ++failures;
}

int main() {
	gl2d::RenderWindow window(gl2d::WindowProps("LightLayerLighting", 200, 200));

	if (!window.getNativeWindow()) {
		std::printf("SKIP: no OpenGL context available\n");
		return 77;
	}

	gl2d::LightLayer lighting(200, 200);
	if (!lighting.isValid()) {
		std::printf("FAIL: LightLayer invalid\n");
		return 1;
	}
	lighting.setAmbientColor(gl2d::Color(50, 50, 50));

	/* White scene, so a pixel after the composite reads the light map's value directly. */
	gl2d::Light light(80.0f, gl2d::Color::WHITE);
	light.setPosition(gl2d::Vec2(100.0f, 100.0f));
	lighting.addLight(light);
	lighting.addLight(light); /* a second add must not double the light */

	if (lighting.getLightCount() != 1) {
		std::printf("FAIL: addLight added the same light twice (count %zu)\n", lighting.getLightCount());
		++failures;
	}

	window.clear(gl2d::Color::WHITE);
	lighting.render(window, window.getView());
	lighting.composite(window);

	unsigned char pixel[4];

	/* Center: ambient 50 + full light 255, clamped to 255 -> the scene shows unchanged. */
	readMiddleRow(window, 100, pixel);
	expectNear("at the light's center the scene is unchanged", pixel, 255, 255, 255, 2);

	/* Half the radius out: (1 - 0.5)^2 = 0.25 of the light -> 64, plus the ambient 50. */
	readMiddleRow(window, 140, pixel);
	expectNear("half way to the edge: ambient + 25% of the light", pixel, 114, 114, 114, 8);

	/* Past the radius: the ambient alone. */
	readMiddleRow(window, 195, pixel);
	expectNear("outside the radius only the ambient remains", pixel, 50, 50, 50, 2);

	/* A spot light on the same spot, pointing right (rotation 0), 60 degrees wide: it lights a point
	 * ahead of it and leaves one behind it at the ambient value. */
	lighting.clearLights();
	gl2d::Light spot(90.0f, gl2d::Color::WHITE);
	spot.setPosition(gl2d::Vec2(100.0f, 100.0f));
	spot.setConeAngle(60.0f);
	spot.setFalloff(0.5f);
	lighting.addLight(spot);

	window.clear(gl2d::Color::WHITE);
	lighting.render(window, window.getView());
	lighting.composite(window);

	readMiddleRow(window, 130, pixel);
	expectNear("in front of a spot light the scene is lit", pixel, 255, 255, 255, 12);
	readMiddleRow(window, 70, pixel);
	expectNear("behind a spot light only the ambient remains", pixel, 50, 50, 50, 2);

	/* The composite leaves the window's view and framebuffer as it found them: something drawn after
	 * it, with the default view, lands where it was told and is not darkened. */
	window.clear(gl2d::Color::WHITE);
	lighting.render(window, window.getView());
	lighting.composite(window);
	gl2d::RectangleShape hud(gl2d::Vec2(20.0f, 20.0f));
	hud.setPosition(gl2d::Vec2(180.0f, 90.0f));
	hud.setColor(gl2d::Color(255, 0, 0));
	window.draw(hud);

	readMiddleRow(window, 190, pixel);
	expectNear("a draw after composite is unlit and lands in place", pixel, 255, 0, 0, 2);

	std::printf("%s\n", failures == 0 ? "PASS" : "FAIL");
	return failures == 0 ? 0 : 1;
}
