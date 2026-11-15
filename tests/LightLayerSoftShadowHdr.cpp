#include "gl2d/Gl2d.hpp"
#include <glad/gl.h>
#include <cstdio>
#include <cstdlib>
#include <memory>

static int failures = 0;

/** @brief Reads one pixel of the window, `y` counted from the top as the engine's world is. */
static unsigned char readRed(gl2d::RenderWindow& window, int x, int y) {
	unsigned char pixel[4];
	window.setRenderTarget();
	glBindFramebuffer(GL_FRAMEBUFFER, 0);
	glReadPixels(x, window.getHeight() - 1 - y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
	return pixel[0];
}

static void expectNear(const char* what, int actual, int expected, int tolerance) {
	bool ok = std::abs(actual - expected) <= tolerance;
	std::printf("  %-62s %3d  (expected %3d +/- %d)  %s\n", what, actual, expected, tolerance,
			ok ? "OK" : "FAIL");
	if (!ok) ++failures;
}

/**
 * @brief Lights a gray of 100 with an intensity-2 light that has an occluder in reach, through a
 * `LightingEffect`, and reads the light's center.
 *
 * @param window Window to render through.
 * @param softness Shadow softness of the light, in light-map pixels.
 * @return The red channel at the light's center.
 */
static int litCenter(gl2d::RenderWindow& window, float softness) {
	gl2d::LightLayer lighting(200, 200);
	lighting.setAmbientColor(gl2d::Color::BLACK);
	gl2d::PostProcessChain chain(window, 200, 200);
	auto effect = std::make_shared<gl2d::LightingEffect>(lighting);
	chain.addEffect(effect);

	gl2d::Light light(80.0f, gl2d::Color::WHITE);
	light.setPosition(gl2d::Vec2(100.0f, 100.0f));
	light.setIntensity(2.0f);
	/* Flat (falloff near 0): the blur also softens the light itself, and on the default falloff's
	 * pointed peak that alone would lower the center, hiding what this test is about. */
	light.setFalloff(0.01f);
	light.setShadowSoftness(softness);
	lighting.addLight(light);

	/* Far to the side, but within reach, so the light takes the shadowed (scratch) path. */
	gl2d::Occluder box;
	box.setAsRectangle(gl2d::Vec2(5.0f, 5.0f));
	box.setPosition(gl2d::Vec2(170.0f, 100.0f));
	lighting.addOccluder(box);

	chain.clear(gl2d::Color(100, 100, 100));
	chain.display();
	int red = readRed(window, 100, 100);
	window.display();
	return red;
}

int main() {
	gl2d::RenderWindow window(gl2d::WindowProps("LightLayerSoftShadowHdr", 200, 200));

	if (!window.getNativeWindow()) {
		std::printf("SKIP: no OpenGL context available\n");
		return 77;
	}

	/* The scratch is RGBA16F so a light above 1 survives into the light map. A soft shadow blurs the
	 * scratch, and BlurEffect's intermediate target used to be RGBA8: the light came out clamped to
	 * 1, so the scene read 100 instead of 200 as soon as any softness was set. */
	expectNear("hard shadows: intensity 2 doubles the gray", litCenter(window, 0.0f), 197, 6);
	expectNear("soft shadows: intensity 2 still doubles it", litCenter(window, 8.0f), 197, 6);

	if (failures != 0) {
		std::printf("FAIL (%d)\n", failures);
		return 1;
	}
	std::printf("PASS\n");
	return 0;
}
