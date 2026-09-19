/* engine-cr.md, 4.6: NinePatchSprite clamped its borders to >= 0 but not to the texture rect. With a
 * border wider than textureRect, srcX[2] = rectWidth - borderRight went negative and the right column
 * sampled *left* of the rect -- the neighboring frame, in an atlas. The atlas here is 8x4: a red frame
 * on the left, a green one on the right; the sprite shows only the green frame, with a right border
 * of 6 texels against a 4-texel-wide rect. Nothing red may ever reach the screen. */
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

/* Counts red and green pixels in the window rect [x0, x1) x [y0, y1), top-left origin. */
static void countColors(int x0, int y0, int x1, int y1, int h, int& red, int& green) {
	int width = x1 - x0;
	int height = y1 - y0;
	std::vector<unsigned char> pixels(static_cast<std::size_t>(width) * height * 4);
	glReadPixels(x0, h - y1, width, height, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
	red = 0;
	green = 0;
	for (std::size_t i = 0; i < pixels.size(); i += 4) {
		red += pixels[i] > 128 ? 1 : 0;
		green += pixels[i + 1] > 128 ? 1 : 0;
	}
}

static void drawAndCheck(gl2d::RenderWindow& window, gl2d::NinePatchSprite& sprite, const char* label, int h) {
	window.clear(gl2d::Color(0, 0, 0));
	window.draw(sprite);
	window.setView(window.getView());
	glFinish();

	int red = 0;
	int green = 0;
	countColors(10, 10, 50, 50, h, red, green);
	std::printf("%s: red=%d green=%d\n", label, red, green);
	check("no texel of the neighboring (red) frame is sampled", red == 0);
	check("the whole sprite is drawn from its own (green) frame", green == 40 * 40);
}

int main() {
	const int w = 100, h = 100;
	gl2d::RenderWindow window(gl2d::WindowProps("NinePatchBorderClamp", w, h));
	if (!window.getNativeWindow()) {
		std::printf("SKIP: no OpenGL context available\n");
		return 77;
	}

	std::vector<unsigned char> texels(8 * 4 * 4);
	for (int y = 0; y < 4; ++y) {
		for (int x = 0; x < 8; ++x) {
			unsigned char* texel = &texels[static_cast<std::size_t>(y * 8 + x) * 4];
			texel[0] = x < 4 ? 255 : 0;
			texel[1] = x < 4 ? 0 : 255;
			texel[2] = 0;
			texel[3] = 255;
		}
	}
	auto atlas = std::make_shared<gl2d::Texture2D>(8u, 4u);
	atlas->setData(texels.data(), static_cast<uint32_t>(texels.size()));
	atlas->setSmooth(false);

	gl2d::NinePatchSprite sprite(atlas);
	sprite.setTextureRect(gl2d::IntRect(4, 0, 4, 4));
	sprite.setSize(gl2d::Vec2(4.0f, 4.0f));
	sprite.setPosition(gl2d::Vec2(10.0f, 10.0f));
	sprite.setScale(gl2d::Vec2(10.0f, 10.0f));

	sprite.setBorder(0, 0, 6, 0);
	drawAndCheck(window, sprite, "right border wider than the rect", h);

	sprite.setBorder(3, 5, 3, 1);
	drawAndCheck(window, sprite, "both axes' border sums wider than the rect", h);

	std::printf("%s\n", fails == 0 ? "ALL PASS" : "TESTS FAILED");
	return fails == 0 ? 0 : 1;
}
