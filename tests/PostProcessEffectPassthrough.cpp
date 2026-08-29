#include "gl2d/Gl2d.hpp"
#include <glad/gl.h>
#include <cstdio>
#include <cstdlib>
#include <memory>

static int failures = 0;

static void readCenter(gl2d::RenderWindow& window, gl2d::RenderTexture& target, unsigned char (&out)[4]) {
	glBindFramebuffer(GL_FRAMEBUFFER, target.getRendererId());
	glReadPixels(static_cast<int>(target.getWidth()) / 2, static_cast<int>(target.getHeight()) / 2,
			1, 1, GL_RGBA, GL_UNSIGNED_BYTE, out);
	glBindFramebuffer(GL_FRAMEBUFFER, 0);

	window.setRenderTarget();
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
	gl2d::RenderWindow window(gl2d::WindowProps("PostProcessEffectPassthrough", 200, 200));

	if (!window.getNativeWindow()) {
		std::printf("SKIP: no OpenGL context available\n");
		return 77;
	}

	/* PostProcessEffect requires an effect to write its destination even when it turns out it cannot
	 * run: a chain commits to the effect the moment isValid() says yes, and reads the destination
	 * straight afterwards. An effect that returned without drawing would leave the *previous*
	 * frame's ping-pong contents there and feed them to the rest of the chain.
	 *
	 * The reachable trigger for that from a test is an unusable source (an allocation failure of an
	 * effect's own intermediate target takes the identical branch, but cannot be provoked on
	 * demand). Both effects must fall back to blitPassthrough, which -- with no usable source --
	 * writes the engine's white texture, the same fallback every other draw path in the engine uses
	 * for a texture that failed. What matters is that the destination is *written*: the pre-filled
	 * green below must be gone. */
	gl2d::RenderTexture destination(200, 200);

	gl2d::BlurEffect blur;
	window.clear(destination, gl2d::Color(0, 255, 0));
	window.display(destination);
	blur.run(window, nullptr, destination);
	/* blitPassthrough carries no custom shader, so it takes RenderWindow's batched path and is only
	 * on screen once something flushes -- exactly as its documentation says, and exactly what
	 * PostProcessChain::display does for it. */
	window.display(destination);

	unsigned char afterBlur[4];
	readCenter(window, destination, afterBlur);
	expectNear("BlurEffect with no usable source still writes its destination", afterBlur, 255, 255, 255, 2);

	gl2d::BloomEffect bloom;
	window.clear(destination, gl2d::Color(0, 255, 0));
	window.display(destination);
	bloom.run(window, nullptr, nullptr, destination);
	window.display(destination);

	unsigned char afterBloom[4];
	readCenter(window, destination, afterBloom);
	expectNear("BloomEffect with no usable source still writes its destination", afterBloom, 255, 255, 255, 2);

	/* And the ordinary path is unaffected: a real source goes through both effects and comes back
	 * changed, so the checks above are not passing merely because everything writes white. */
	gl2d::RenderTexture source(200, 200);
	window.clear(source, gl2d::Color(0, 255, 0));
	window.display(source);

	window.clear(destination, gl2d::Color(255, 0, 255));
	window.display(destination);
	blur.run(window, source.getTexture(), destination);
	window.display(destination);

	unsigned char blurred[4];
	readCenter(window, destination, blurred);
	expectNear("a real source is blurred rather than passed through as white", blurred, 0, 255, 0, 2);

	std::printf("\n%s\n", failures == 0 ? "ALL PASS" : "TESTS FAILED");
	return failures == 0 ? 0 : 1;
}
