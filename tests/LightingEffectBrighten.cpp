#include "gl2d/Gl2d.hpp"
#include <glad/gl.h>
#include <cstdio>
#include <cstdlib>
#include <memory>

static int failures = 0;

/** @brief Reads one pixel on the window's vertical middle row, after flushing what is pending. */
static void readMiddleRow(gl2d::RenderWindow& window, int x, unsigned char (&out)[4]) {
	window.setRenderTarget();
	glBindFramebuffer(GL_FRAMEBUFFER, 0);
	glReadPixels(x, window.getHeight() / 2, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, out);
}

static void expectNear(const char* what, const unsigned char (&actual)[4], int value, int tolerance) {
	bool ok = std::abs(static_cast<int>(actual[0]) - value) <= tolerance
			&& std::abs(static_cast<int>(actual[1]) - value) <= tolerance
			&& std::abs(static_cast<int>(actual[2]) - value) <= tolerance;
	std::printf("  %-58s %3d %3d %3d  (expected %3d +/- %d)  %s\n", what, actual[0], actual[1],
			actual[2], value, tolerance, ok ? "OK" : "FAIL");
	if (!ok) ++failures;
}

int main() {
	gl2d::RenderWindow window(gl2d::WindowProps("LightingEffectBrighten", 200, 200));

	if (!window.getNativeWindow()) {
		std::printf("SKIP: no OpenGL context available\n");
		return 77;
	}

	gl2d::LightLayer lighting(200, 200);
	gl2d::PostProcessChain chain(window, 200, 200);
	auto effect = std::make_shared<gl2d::LightingEffect>(lighting);
	if (!lighting.isValid() || !chain.isValid() || !effect->isValid()) {
		std::printf("FAIL: lighting, chain or effect invalid (no RGBA16F render target?)\n");
		return 1;
	}
	chain.addEffect(effect);

	/* Black ambient, so every value below is the scene's gray times the light alone. Intensity 2 is
	 * the point of the test: the light map holds 2 at the center, and only a float light map applied in
	 * a shader can turn a gray of 100 into 200 -- a MULTIPLY blend caps at 100. */
	lighting.setAmbientColor(gl2d::Color::BLACK);
	gl2d::Light light(80.0f, gl2d::Color::WHITE);
	light.setIntensity(2.0f);
	light.setPosition(gl2d::Vec2(100.0f, 100.0f));
	lighting.addLight(light);

	auto frame = [&]() {
		chain.clear(gl2d::Color(100, 100, 100));
		chain.display();
	};

	unsigned char pixel[4];

	frame();
	readMiddleRow(window, 100, pixel);
	/* 200 at the light's exact center; the texel read sits half a texel off it, where the light is
	 * 2 * (1 - 0.5/80)^2 = 1.975, i.e. 197. */
	expectNear("light 2 over a gray of 100 brightens it to ~200", pixel, 197, 4);

	/* Half the radius out: 2 * (1 - 0.5)^2 = 0.5 -> 100 * 0.5. */
	readMiddleRow(window, 140, pixel);
	expectNear("half way to the edge: 2 * 0.25 of the scene", pixel, 50, 8);

	readMiddleRow(window, 195, pixel);
	expectNear("outside the radius the scene is black", pixel, 0, 2);

	effect->setExposure(0.5f);
	frame();
	readMiddleRow(window, 100, pixel);
	expectNear("exposure 0.5 halves the center back to ~99", pixel, 99, 4);

	std::printf("%s\n", failures == 0 ? "PASS" : "FAIL");
	return failures == 0 ? 0 : 1;
}
