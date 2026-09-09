#include "gl2d/Gl2d.hpp"
#include <glad/gl.h>
#include <cstdio>
#include <memory>

static int failures = 0;

static void readPixel(int screenX, int screenY, int windowHeight, unsigned char (&out)[4]) {
	glReadPixels(screenX, windowHeight - 1 - screenY, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, out);
}

static void expectAtLeast(const char* what, unsigned char actual, unsigned char minimum) {
	bool ok = actual >= minimum;
	std::printf("  %-60s %3d  (expected >= %3d)  %s\n", what, actual, minimum, ok ? "OK" : "FAIL");
	if (!ok) ++failures;
}

static void expectAtMost(const char* what, unsigned char actual, unsigned char maximum) {
	bool ok = actual <= maximum;
	std::printf("  %-60s %3d  (expected <= %3d)  %s\n", what, actual, maximum, ok ? "OK" : "FAIL");
	if (!ok) ++failures;
}

int main() {
	gl2d::RenderWindow window(gl2d::WindowProps("GlowEffect", 200, 200));

	if (!window.getNativeWindow()) {
		std::printf("SKIP: no OpenGL context available\n");
		return 77;
	}

	/* A white square on a fully transparent layer -- GlowEffect derives its halo from this
	 * layer's alpha channel alone, the same split examples/glow/Main.cpp uses, unlike
	 * BloomEffect which thresholds a full opaque scene by brightness. */
	gl2d::RenderTexture contentLayer(200, 200);
	gl2d::RenderTexture glowingLayer(200, 200);

	gl2d::RectangleShape square(gl2d::Vec2(40.0f, 40.0f));
	square.setPosition(gl2d::Vec2(80.0f, 80.0f));
	square.setColor(gl2d::Color::WHITE);

	window.clear(contentLayer, gl2d::Color(0, 0, 0, 0));
	window.draw(square);
	window.display(contentLayer);

	gl2d::GlowEffect glow(6.0f, gl2d::Color(0, 200, 255), 1.5f);
	glow.run(window, contentLayer.getTexture(), glowingLayer);

	/* Composite onto an opaque dark page, the same way the example does: the halo's alpha must
	 * extend past the source's own silhouette for this to show anything at all outside the
	 * square, so this also exercises that the composite's outAlpha term is doing its job. */
	window.clear(gl2d::Color(10, 10, 10));
	window.drawQuad(gl2d::Mat4::identity(), gl2d::Vec2(200.0f, 200.0f), gl2d::Color::WHITE,
			glowingLayer.getTexture(), nullptr, gl2d::BlendMode::ALPHA);
	window.setView(window.getView());
	glFinish();

	unsigned char center[4];
	unsigned char justOutside[4];
	unsigned char far[4];
	readPixel(100, 100, 200, center);      /* deep inside the square */
	readPixel(70, 100, 200, justOutside);  /* 10 texels left of the square's edge, within blur reach */
	readPixel(10, 10, 200, far);           /* far corner, well outside the blur's ~24-texel reach */

	expectAtLeast("the square itself stays fully bright (additive composite never darkens)", center[0], 250);
	expectAtLeast("just outside the square, the cyan halo bleeds onto the page", justOutside[2], 40);
	expectAtMost("far from the square, the dark page is untouched by the halo", far[0], 20);

	/* Zero intensity must reduce to "no visible halo beyond the source's own silhouette" --
	 * catches a composite that adds the tinted, blurred layer regardless of u_Intensity. */
	glow.setIntensity(0.0f);
	glow.run(window, contentLayer.getTexture(), glowingLayer);

	window.clear(gl2d::Color(10, 10, 10));
	window.drawQuad(gl2d::Mat4::identity(), gl2d::Vec2(200.0f, 200.0f), gl2d::Color::WHITE,
			glowingLayer.getTexture(), nullptr, gl2d::BlendMode::ALPHA);
	window.setView(window.getView());
	glFinish();

	unsigned char zeroIntensityOutside[4];
	readPixel(70, 100, 200, zeroIntensityOutside);
	expectAtMost("zero intensity leaves no halo outside the square", zeroIntensityOutside[0], 20);

	/* An invalid source must still leave the destination usable (blitPassthrough), the same
	 * invariant PostProcessEffectPassthrough.cpp covers for BlurEffect/BloomEffect/DropShadowEffect:
	 * blitPassthrough with no usable source falls back to the engine's white texture, so the stale
	 * green left in glowingLayer beforehand must be gone -- its red channel (0 in the stale green,
	 * 255 in white) is what discriminates the two. */
	window.clear(glowingLayer, gl2d::Color(0, 200, 0, 255));
	glow.run(window, nullptr, glowingLayer);
	window.clear(gl2d::Color(0, 0, 0));
	window.drawQuad(gl2d::Mat4::identity(), gl2d::Vec2(200.0f, 200.0f), gl2d::Color::WHITE,
			glowingLayer.getTexture(), nullptr, gl2d::BlendMode::ALPHA);
	window.setView(window.getView());
	glFinish();

	unsigned char passthrough[4];
	readPixel(100, 100, 200, passthrough);
	expectAtLeast("a null source is passed through rather than leaving stale content", passthrough[0], 200);

	std::printf("\n%s\n", failures == 0 ? "ALL PASS" : "TESTS FAILED");
	return failures == 0 ? 0 : 1;
}
