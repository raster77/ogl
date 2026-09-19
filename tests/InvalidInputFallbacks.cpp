/* engine-cr.md, 4.7 and 4.8: two draw paths that turned an invalid input into the wrong picture
 * instead of the documented one.
 *   - Canvas::drawImage with an invalid texture: the native-size overload drew nothing (the texture
 *     is 0x0), but the two sized overloads drew a *white rectangle*, since drawQuad falls back to the
 *     white texture. All three must draw nothing.
 *   - SdfText with an invalid custom shader: passed on as-is, drawQuad used RenderWindow's default
 *     shader, which reads the distance atlas as coverage -- blurry halos instead of glyphs. It must
 *     fall back to the font's own SDF shader, i.e. draw exactly what no custom shader draws. */
#include "gl2d/Gl2d.hpp"
#include <glad/gl.h>
#include <cstdio>
#include <memory>
#include <vector>

static int fails = 0;
static void check(const char* what, bool ok) {
	std::printf("  %-72s %s\n", what, ok ? "OK" : "FAIL");
	if (!ok) ++fails;
}

static std::vector<unsigned char> readWindow(gl2d::RenderWindow& window, int w, int h) {
	window.setView(window.getView());
	glFinish();
	std::vector<unsigned char> pixels(static_cast<std::size_t>(w) * h * 4);
	glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
	return pixels;
}

static bool allBlack(const std::vector<unsigned char>& pixels) {
	for (std::size_t i = 0; i < pixels.size(); i += 4) {
		if (pixels[i] != 0 || pixels[i + 1] != 0 || pixels[i + 2] != 0) {
			return false;
		}
	}
	return true;
}

static int differingPixels(const std::vector<unsigned char>& a, const std::vector<unsigned char>& b) {
	int count = 0;
	for (std::size_t i = 0; i < a.size(); i += 4) {
		if (a[i] != b[i] || a[i + 1] != b[i + 1] || a[i + 2] != b[i + 2]) {
			++count;
		}
	}
	return count;
}

int main() {
	const int w = 200, h = 120;
	gl2d::RenderWindow window(gl2d::WindowProps("InvalidInputFallbacks", w, h));
	if (!window.getNativeWindow()) {
		std::printf("SKIP: no OpenGL context available\n");
		return 77;
	}

	std::printf("Canvas::drawImage with an invalid texture:\n");
	auto missing = std::make_shared<gl2d::Texture2D>("assets/does-not-exist.png");
	check("the texture is indeed invalid", !missing->isValid());
	gl2d::Canvas canvas(window);

	window.clear(gl2d::Color(0, 0, 0));
	canvas.drawImage(missing, 10.0f, 10.0f);
	check("native-size overload draws nothing", allBlack(readWindow(window, w, h)));

	window.clear(gl2d::Color(0, 0, 0));
	canvas.drawImage(missing, 10.0f, 10.0f, 80.0f, 80.0f);
	check("sized overload draws nothing (no white rectangle)", allBlack(readWindow(window, w, h)));

	window.clear(gl2d::Color(0, 0, 0));
	canvas.drawImage(missing, 0.0f, 0.0f, 4.0f, 4.0f, 10.0f, 10.0f, 80.0f, 80.0f);
	check("sub-rectangle overload draws nothing (no white rectangle)", allBlack(readWindow(window, w, h)));

	std::printf("SdfText with an invalid custom shader:\n");
	auto font = std::make_shared<gl2d::SdfFont>("assets/Roboto-Regular.ttf");
	check("font loads", font->isValid());
	auto brokenShader = std::make_shared<gl2d::Shader>("not glsl", "not glsl either");
	check("the custom shader is indeed invalid", !brokenShader->isValid());

	gl2d::SdfText text(font, "Hag", 64.0f);
	text.setPosition(gl2d::Vec2(10.0f, 10.0f));

	window.clear(gl2d::Color(0, 0, 0));
	window.draw(text);
	std::vector<unsigned char> reference = readWindow(window, w, h);
	check("the reference draw puts ink on screen", !allBlack(reference));

	window.clear(gl2d::Color(0, 0, 0));
	window.draw(text, gl2d::RenderStates(brokenShader));
	std::vector<unsigned char> withBroken = readWindow(window, w, h);
	int differing = differingPixels(reference, withBroken);
	std::printf("  pixels differing from the reference: %d\n", differing);
	check("falls back to the font's SDF shader: same pixels as no custom shader", differing == 0);

	std::printf("%s\n", fails == 0 ? "ALL PASS" : "TESTS FAILED");
	return fails == 0 ? 0 : 1;
}
