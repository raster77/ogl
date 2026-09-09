#include "gl2d/Gl2d.hpp"
#include <glad/gl.h>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <vector>

/*
 * Written alongside NinePatchSprite (see ../new-features.md, "Nine-patch (9-slice)"). Builds a 12x12
 * texture with nine flat, distinct colors -- one per source cell of a border=4 nine-patch grid -- so
 * each destination cell can be checked by exact color rather than by eye. Covers: corner cells sample
 * their own texel-exact color regardless of target size; edge cells stretch along one axis only;
 * the center cell samples the middle color; and setBorder's proportional-shrink clamp when the target
 * size is smaller than the border sum on an axis (no crash, no cell overlap/wraparound -- verified by
 * color, not just absence of a crash). A texture-less sprite draws nothing rather than crashing.
 */

namespace {

constexpr uint32_t CELL = 4;
constexpr uint32_t TEXTURE_SIZE = CELL * 3;

/* [row][col] -> RGB. Row/col 0 = top/left, 1 = middle, 2 = bottom/right, matching NinePatchSprite's
 * own dest grid layout. */
constexpr uint8_t CELL_COLOR[3][3][3] = {
	{ { 255, 0, 0 }, { 0, 255, 0 }, { 0, 0, 255 } },
	{ { 255, 255, 0 }, { 255, 0, 255 }, { 0, 255, 255 } },
	{ { 128, 128, 128 }, { 255, 128, 0 }, { 128, 0, 255 } },
};

std::shared_ptr<gl2d::Texture2D> buildNinePatchTestTexture() {
	std::vector<uint8_t> pixels(static_cast<std::size_t>(TEXTURE_SIZE) * TEXTURE_SIZE * 4);
	for (uint32_t y = 0; y < TEXTURE_SIZE; ++y) {
		uint32_t row = y / CELL;
		for (uint32_t x = 0; x < TEXTURE_SIZE; ++x) {
			uint32_t col = x / CELL;
			std::size_t offset = (static_cast<std::size_t>(y) * TEXTURE_SIZE + x) * 4;
			pixels[offset + 0] = CELL_COLOR[row][col][0];
			pixels[offset + 1] = CELL_COLOR[row][col][1];
			pixels[offset + 2] = CELL_COLOR[row][col][2];
			pixels[offset + 3] = 255;
		}
	}

	auto texture = std::make_shared<gl2d::Texture2D>(TEXTURE_SIZE, TEXTURE_SIZE);
	texture->setData(pixels.data(), static_cast<uint32_t>(pixels.size()));
	texture->setSmooth(false);
	return texture;
}

int fails = 0;

void check(const char* what, bool ok) {
	std::printf("  %-58s %s\n", what, ok ? "OK" : "FAIL");
	if (!ok) {
		++fails;
	}
}

void pixelIs(const char* what, int sx, int sy, int h, int r, int g, int b) {
	unsigned char p[4] = { 0, 0, 0, 0 };
	glReadPixels(sx, h - sy, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, p);
	bool ok = p[0] == r && p[1] == g && p[2] == b;
	std::printf("  %-58s %3d %3d %3d (expected %3d %3d %3d) %s\n", what, p[0], p[1], p[2], r, g, b,
			ok ? "OK" : "FAIL");
	if (!ok) {
		++fails;
	}
}

} /* namespace */

int main() {
	gl2d::WindowProps props("NinePatchSprite", 200, 200);
	gl2d::RenderWindow window(props);

	if (!window.getNativeWindow()) {
		std::printf("SKIP: no OpenGL context available\n");
		return 77;
	}
	const int h = window.getHeight();

	auto texture = buildNinePatchTestTexture();

	std::printf("Regular size (100x80, border=4): corners exact, edges stretch one axis, center "
			"stretches both:\n");
	window.clear(gl2d::Color(10, 10, 10));

	gl2d::NinePatchSprite panel(texture);
	panel.setBorder(CELL);
	panel.setSize(gl2d::Vec2(100.0f, 80.0f));
	panel.setPosition(gl2d::Vec2(10.0f, 10.0f));
	window.draw(panel);

	window.setView(window.getView());
	glFinish();

	pixelIs("top-left corner",     11,  11, h, 255,   0,   0);
	pixelIs("top edge (stretched)",60,  11, h,   0, 255,   0);
	pixelIs("top-right corner",   108,  11, h,   0,   0, 255);
	pixelIs("left edge (stretched)",11, 50, h, 255, 255,   0);
	pixelIs("center (both stretched)",60,50, h, 255,   0, 255);
	pixelIs("right edge (stretched)",108,50, h,  0, 255, 255);
	pixelIs("bottom-left corner",  11,  88, h, 128, 128, 128);
	pixelIs("bottom edge (stretched)",60,88, h, 255, 128,   0);
	pixelIs("bottom-right corner",108,  88, h, 128,   0, 255);

	std::printf("Target width (6) smaller than the border sum (8): both insets shrink "
			"proportionally, no overlap/wraparound:\n");
	window.clear(gl2d::Color(10, 10, 10));

	gl2d::NinePatchSprite narrow(texture);
	narrow.setBorder(CELL);
	narrow.setSize(gl2d::Vec2(6.0f, 80.0f));
	narrow.setPosition(gl2d::Vec2(130.0f, 10.0f));
	window.draw(narrow);

	window.setView(window.getView());
	glFinish();

	pixelIs("shrunk top-left corner",   131,  11, h, 255,   0,   0);
	pixelIs("shrunk top-right corner",  134,  11, h,   0,   0, 255);
	pixelIs("shrunk left edge (center cell collapsed away)", 131, 50, h, 255, 255,   0);
	pixelIs("shrunk right edge",        134,  50, h,   0, 255, 255);
	pixelIs("shrunk bottom-left corner",131,  88, h, 128, 128, 128);
	pixelIs("shrunk bottom-right corner",134, 88, h, 128,   0, 255);
	check("no GL error from the clamped panel", glGetError() == GL_NO_ERROR);

	std::printf("A nine-patch sprite with no texture set draws nothing rather than crashing:\n");
	window.clear(gl2d::Color(0, 0, 0));
	gl2d::NinePatchSprite empty;
	empty.setBorder(CELL);
	empty.setSize(gl2d::Vec2(50.0f, 50.0f));
	window.draw(empty);
	window.setView(window.getView());
	glFinish();
	pixelIs("background untouched", 20, 20, h, 0, 0, 0);
	check("no GL error from the texture-less sprite", glGetError() == GL_NO_ERROR);

	std::printf("%s: %d check(s) failed\n", fails == 0 ? "PASS" : "FAIL", fails);
	return fails == 0 ? 0 : 1;
}
