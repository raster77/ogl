#include "gl2d/Gl2d.hpp"
#include <glad/gl.h>
#include <cstdio>
#include <cstdlib>
#include <memory>

static int failures = 0;

/**
 * @brief Reads the center texel of a render texture, straight from its own framebuffer.
 *
 * Every field this test renders is uniform, so the render texture's bottom-up row order (see
 * RenderTexture) makes no difference to which texel comes back.
 */
static void readCenter(gl2d::RenderWindow& window, gl2d::RenderTexture& target, unsigned char (&out)[4]) {
	glBindFramebuffer(GL_FRAMEBUFFER, target.getRendererId());
	glReadPixels(static_cast<int>(target.getWidth()) / 2, static_cast<int>(target.getHeight()) / 2,
			1, 1, GL_RGBA, GL_UNSIGNED_BYTE, out);
	glBindFramebuffer(GL_FRAMEBUFFER, 0);

	/* Hands the engine's own render-target bookkeeping back the binding this function borrowed. */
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
	gl2d::RenderWindow window(gl2d::WindowProps("BloomEffectSceneless", 200, 200));

	if (!window.getNativeWindow()) {
		std::printf("SKIP: no OpenGL context available\n");
		return 77;
	}

	/* Uniform fields rather than shapes: the blur of a uniform field clamped at its edges is the
	 * same uniform field, so every expected value below is exact arithmetic on the composite rather
	 * than something that depends on the kernel. */
	gl2d::RenderTexture sourceTarget(200, 200);
	gl2d::RenderTexture sceneTarget(200, 200);
	gl2d::RenderTexture destination(200, 200);

	/* 200/255 = 0.784 brightness, comfortably over the 0.35 threshold, so the bright-pass keeps it
	 * whole (smoothstep saturates at threshold + 0.4 = 0.75) and the glow is exactly the source. */
	window.clear(sourceTarget, gl2d::Color(200, 50, 50));
	window.display(sourceTarget);

	/* Dark blue, well under the threshold: it contributes to the composite only as the scene term,
	 * never as glow, so a red reading isolates the glow and a blue one isolates the scene. */
	window.clear(sceneTarget, gl2d::Color(0, 0, 60));
	window.display(sceneTarget);

	gl2d::BloomEffect bloom;
	/* 0.5 rather than the 1.6 default so that nothing this test measures saturates: at 1.6 both the
	 * correct and the incorrect composite clip to 255 and the check proves nothing. */
	bloom.setIntensity(0.5f);

	/* Scene first, so that the sceneless run below has a u_Scene uniform already pointed at texture
	 * unit 1 to be dragged back off -- the stale-unit case this ordering exists to catch. */
	bloom.run(window, sourceTarget.getTexture(), sceneTarget.getTexture(), destination);
	window.display(destination);

	unsigned char withScene[4];
	readCenter(window, destination, withScene);

	/* scene + glow * intensity, per channel:
	 *   r = 0    + 0.784 * 0.5 = 0.392 -> 100
	 *   g = 0    + 0.196 * 0.5 = 0.098 ->  25
	 *   b = 0.235 + 0.196 * 0.5 = 0.333 ->  85 */
	expectNear("with a scene, the glow is added on top of it", withScene, 100, 25, 85, 4);

	bloom.run(window, sourceTarget.getTexture(), nullptr, destination);
	window.display(destination);

	unsigned char withoutScene[4];
	readCenter(window, destination, withoutScene);

	/* glow * intensity alone -- the same red and green as above, and the scene's blue gone.
	 *
	 * Two distinct bugs land here. Leaving u_Scene unset makes it read texture unit 0, which holds
	 * this pass's own glow, so the composite becomes glow + glow * intensity = 0.784 * 1.5 = 255
	 * (clipped) on red. Leaving it on the unit the run above gave it makes it sample whatever now
	 * sits on unit 1 -- with this call ordering, still the scene, so blue would come back 85. Both
	 * are excluded by expecting the bare glow. */
	expectNear("without a scene, the bare glow is written (no scene term)", withoutScene, 100, 25, 25, 4);

	std::printf("\n%s\n", failures == 0 ? "ALL PASS" : "TESTS FAILED");
	return failures == 0 ? 0 : 1;
}
