#include "gl2d/Gl2d.hpp"
#include <glad/gl.h>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <memory>
#include <vector>

static int failures = 0;

static constexpr uint32_t SIZE = 64;

static std::vector<unsigned char> readTarget(gl2d::RenderWindow& window, gl2d::RenderTexture& target) {
	std::vector<unsigned char> pixels(SIZE * SIZE * 4);
	glBindFramebuffer(GL_FRAMEBUFFER, target.getRendererId());
	glReadPixels(0, 0, static_cast<int>(SIZE), static_cast<int>(SIZE), GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
	glBindFramebuffer(GL_FRAMEBUFFER, 0);

	window.setRenderTarget();
	return pixels;
}

/* Runs one effect twice -- once on a file-style texture (not flipped), once on the same image copied
 * upright into a RenderTexture (flipped, the case every PostProcessChain input already is and
 * tests/PostProcessIdentity.cpp covers) -- and expects the same output from both. */
static void expectSameOutput(const char* what, gl2d::RenderWindow& window,
		const std::function<void(const std::shared_ptr<gl2d::Texture2D>&, gl2d::RenderTexture&)>& run,
		const std::shared_ptr<gl2d::Texture2D>& fileTexture, gl2d::RenderTexture& reference) {
	gl2d::RenderTexture fromFile(SIZE, SIZE);
	gl2d::RenderTexture fromTarget(SIZE, SIZE);

	window.clear(fromFile, gl2d::Color(0, 0, 0, 0));
	window.display(fromFile);
	run(fileTexture, fromFile);
	window.display(fromFile);

	window.clear(fromTarget, gl2d::Color(0, 0, 0, 0));
	window.display(fromTarget);
	run(reference.getTexture(), fromTarget);
	window.display(fromTarget);

	std::vector<unsigned char> a = readTarget(window, fromFile);
	std::vector<unsigned char> b = readTarget(window, fromTarget);

	int worst = 0;
	for (std::size_t i = 0; i < a.size(); ++i) {
		worst = std::max(worst, std::abs(static_cast<int>(a[i]) - static_cast<int>(b[i])));
	}

	bool ok = worst <= 3;
	std::printf("  %-62s max diff %3d  %s\n", what, worst, ok ? "OK" : "FAIL");
	if (!ok) ++failures;
}

int main() {
	gl2d::RenderWindow window(gl2d::WindowProps("EffectRunFileTexture", 200, 200));

	if (!window.getNativeWindow()) {
		std::printf("SKIP: no OpenGL context available\n");
		return 77;
	}

	/* GlowEffect/DropShadowEffect/BloomEffect composite a second input (u_Source/u_Scene) through
	 * the texture coordinates drawQuad laid out for their own intermediate target -- a
	 * RenderTexture, so flipped. That second input only lined up when it was flipped too: always
	 * true inside a chain, never true for a file-loaded texture handed to the public run(). The
	 * source then came out upside down against its own halo/shadow, and DropShadowEffect's offset
	 * pointed the wrong way on top of that.
	 *
	 * The image is deliberately asymmetric top-to-bottom: an opaque bright square in the upper
	 * part of an otherwise transparent texture, so any vertical flip shows up. */
	std::vector<unsigned char> image(SIZE * SIZE * 4, 0);
	for (uint32_t y = 6; y < 22; ++y) {
		for (uint32_t x = 20; x < 44; ++x) {
			unsigned char* texel = &image[(y * SIZE + x) * 4];
			texel[0] = 255;
			texel[1] = 220;
			texel[2] = 40;
			texel[3] = 255;
		}
	}

	auto fileTexture = std::make_shared<gl2d::Texture2D>(SIZE, SIZE);
	fileTexture->setData(image.data(), static_cast<uint32_t>(image.size()));

	if (fileTexture->arePixelsFlipped()) {
		std::printf("  a texture filled through setData must not report flipped pixels  FAIL\n");
		return 1;
	}

	/* The same image, upright, inside a RenderTexture -- a Sprite draw goes through drawQuad, which
	 * already honors both conventions. */
	gl2d::RenderTexture reference(SIZE, SIZE);
	window.clear(reference, gl2d::Color(0, 0, 0, 0));
	gl2d::Sprite sprite(fileTexture);
	window.draw(sprite, gl2d::RenderStates(gl2d::BlendMode::NONE));
	window.display(reference);

	gl2d::GlowEffect glow(4.0f, gl2d::Color(0, 200, 255), 1.0f);
	expectSameOutput("GlowEffect::run on a file texture matches a RenderTexture's", window,
			[&](const std::shared_ptr<gl2d::Texture2D>& source, gl2d::RenderTexture& destination) {
				glow.run(window, source, destination);
			}, fileTexture, reference);

	gl2d::DropShadowEffect shadow(gl2d::Vec2(3.0f, 12.0f), 2.0f, gl2d::Color(0, 0, 0, 200));
	expectSameOutput("DropShadowEffect::run on a file texture matches a RenderTexture's", window,
			[&](const std::shared_ptr<gl2d::Texture2D>& source, gl2d::RenderTexture& destination) {
				shadow.run(window, source, destination);
			}, fileTexture, reference);

	gl2d::BloomEffect bloom(0.3f, 1.0f);
	bloom.setDownscale(1);
	expectSameOutput("BloomEffect::run with a file scene matches a RenderTexture's", window,
			[&](const std::shared_ptr<gl2d::Texture2D>& source, gl2d::RenderTexture& destination) {
				bloom.run(window, source, source, destination);
			}, fileTexture, reference);

	std::printf("\n%s\n", failures == 0 ? "ALL PASS" : "TESTS FAILED");
	return failures == 0 ? 0 : 1;
}
