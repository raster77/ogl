#include "gl2d/Gl2d.hpp"
#include <glad/gl.h>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <vector>

/* Written while applying section 2.3 of ../code-review.md. Font and SdfFont used to expand their
 * single-channel bake to opaque-white RGBA on the CPU before uploading it; they now upload the
 * bitmap as-is into a Texture2D::Format::Alpha texture, which GL swizzles to (1, 1, 1, red) at
 * sampling time. The whole point is that this must be *indistinguishable* on screen, so the checks
 * below compare the two side by side rather than asserting absolute colors.
 *
 * The failure mode being guarded against is a missing or wrong swizzle: an un-swizzled GL_RED
 * texture samples as (red, 0, 0, 1), i.e. alpha 1 everywhere -- glyph quads would come out as
 * opaque red-on-black rectangles, ink and gaps alike, instead of tinted coverage over whatever was
 * already there. */

static int failures = 0;

static void check(const char* what, bool ok) {
	std::printf("  %-66s %s\n", what, ok ? "OK" : "FAIL");
	if (!ok) ++failures;
}

/* glReadPixels' origin is bottom-left; gl2d's is top-left. */
static void readPixel(int x, int y, int windowHeight, unsigned char out[4]) {
	glReadPixels(x, windowHeight - 1 - y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, out);
}

/* Counts, over one rectangle of the window, the three pixel kinds this test reasons about. */
struct BoxScan {
	int inkPixels;
	int untouchedBackgroundPixels;
	int redOnlyPixels;
};

int main() {
	const int SIZE = 200;
	gl2d::RenderWindow window(gl2d::WindowProps("AlphaTexture", SIZE, SIZE));

	/* Window creation fails with no display (headless CI, no X server); see tests/README.md. */
	if (!window.getNativeWindow()) {
		std::printf("SKIP: no OpenGL context available\n");
		return 77;
	}

	/* --- A Format::Alpha texture must sample exactly like the opaque-white RGBA expansion of the
	 * same bitmap. Four coverage steps, NEAREST-filtered so each texel maps to a flat block of
	 * pixels and no interpolation blurs the comparison. --- */
	const unsigned char COVERAGE[4] = {0, 85, 170, 255};

	std::vector<unsigned char> alphaTexels(4);
	std::vector<unsigned char> rgbaTexels(4 * 4);
	for (int i = 0; i < 4; ++i) {
		alphaTexels[i] = COVERAGE[i];
		rgbaTexels[i * 4 + 0] = 255;
		rgbaTexels[i * 4 + 1] = 255;
		rgbaTexels[i * 4 + 2] = 255;
		rgbaTexels[i * 4 + 3] = COVERAGE[i];
	}

	auto alphaTexture = std::make_shared<gl2d::Texture2D>(4, 1, gl2d::Texture2D::Format::Alpha);
	auto rgbaTexture = std::make_shared<gl2d::Texture2D>(4, 1);

	std::printf("Texture2D::Format:\n");
	check("Format::Alpha texture is valid", alphaTexture->isValid());
	check("getFormat() reports Alpha", alphaTexture->getFormat() == gl2d::Texture2D::Format::Alpha);
	check("getFormat() defaults to RGBA", rgbaTexture->getFormat() == gl2d::Texture2D::Format::RGBA);

	/* One byte per texel for Alpha, four for RGBA -- setData's size check is what enforces it. */
	alphaTexture->setData(alphaTexels.data(), static_cast<uint32_t>(alphaTexels.size()));
	rgbaTexture->setData(rgbaTexels.data(), static_cast<uint32_t>(rgbaTexels.size()));
	alphaTexture->setSmooth(false);
	rgbaTexture->setSmooth(false);

	/* Tinted, not white: the tint comes from the vertex color, so this also proves the three color
	 * channels read as 1 rather than as the stored coverage. */
	const gl2d::Color TINT(255, 128, 0);
	const gl2d::Color BACKGROUND(0, 0, 160);

	gl2d::Sprite alphaSprite(alphaTexture);
	alphaSprite.setScale(gl2d::Vec2(20.0f, 40.0f)); /* 4x1 texels -> 80x40 pixels */
	alphaSprite.setPosition(gl2d::Vec2(10.0f, 10.0f));
	alphaSprite.setColor(TINT);

	gl2d::Sprite rgbaSprite(rgbaTexture);
	rgbaSprite.setScale(gl2d::Vec2(20.0f, 40.0f));
	rgbaSprite.setPosition(gl2d::Vec2(10.0f, 70.0f));
	rgbaSprite.setColor(TINT);

	window.clear(BACKGROUND);
	window.draw(alphaSprite);
	window.draw(rgbaSprite);
	/* Forces the batch out without display(), which would swap the buffer being read back. */
	window.setView(window.getView());
	glFinish();

	std::printf("Format::Alpha samples as (1, 1, 1, red), i.e. identically to opaque-white RGBA:\n");
	for (int i = 0; i < 4; ++i) {
		int x = 10 + i * 20 + 10;
		unsigned char fromAlpha[4] = {0, 0, 0, 0};
		unsigned char fromRgba[4] = {0, 0, 0, 0};
		readPixel(x, 30, SIZE, fromAlpha);
		readPixel(x, 90, SIZE, fromRgba);

		bool same = std::abs(fromAlpha[0] - fromRgba[0]) <= 1
				&& std::abs(fromAlpha[1] - fromRgba[1]) <= 1
				&& std::abs(fromAlpha[2] - fromRgba[2]) <= 1;

		/* Straight-alpha blend of TINT over BACKGROUND at this texel's coverage. */
		float coverage = static_cast<float>(COVERAGE[i]) / 255.0f;
		int expectedR = static_cast<int>(255.0f * coverage + 0.5f);
		int expectedB = static_cast<int>(160.0f * (1.0f - coverage) + 0.5f);
		bool blended = std::abs(fromAlpha[0] - expectedR) < 6 && std::abs(fromAlpha[2] - expectedB) < 6;

		char label[128];
		std::snprintf(label, sizeof(label), "coverage %3d: alpha %3d %3d %3d == rgba %3d %3d %3d",
				COVERAGE[i], fromAlpha[0], fromAlpha[1], fromAlpha[2],
				fromRgba[0], fromRgba[1], fromRgba[2]);
		check(label, same);

		std::snprintf(label, sizeof(label), "coverage %3d: blends over the background (r~%d, b~%d)",
				COVERAGE[i], expectedR, expectedB);
		check(label, blended);
	}

	/* --- The two font atlases, the reason this format exists. --- */
	auto font = std::make_shared<gl2d::Font>("assets/Roboto-Regular.ttf");
	auto sdfFont = std::make_shared<gl2d::SdfFont>("assets/Roboto-Regular.ttf");

	std::printf("Font atlases are single-channel:\n");
	check("Font loads", font->isValid());
	check("SdfFont loads", sdfFont->isValid());
	if (!font->isValid() || !sdfFont->isValid()) {
		std::printf("\nTESTS FAILED\n");
		return 1;
	}
	check("Font's atlas is Format::Alpha",
			font->getTexture()->getFormat() == gl2d::Texture2D::Format::Alpha);
	check("SdfFont's atlas is Format::Alpha",
			sdfFont->getTexture()->getFormat() == gl2d::Texture2D::Format::Alpha);

	/* Shape-independent rendering check, run over the whole string's bounding box rather than at
	 * hand-picked glyph coordinates (as SdfTextRendering.cpp has to do for its outline ring): any
	 * rendered string has both ink pixels and gap pixels between its glyphs, and a missing swizzle
	 * destroys the gaps (alpha 1 everywhere) and turns the ink red (green and blue forced to 0),
	 * whatever the font's shapes are -- so this survives a font swap. */
	auto scanBox = [&](int left, int top, int width, int height) {
		BoxScan scan = {0, 0, 0};
		std::vector<unsigned char> pixels(static_cast<size_t>(width) * static_cast<size_t>(height) * 4);
		glReadPixels(left, SIZE - top - height, width, height, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());

		for (size_t i = 0; i < pixels.size(); i += 4) {
			int r = pixels[i];
			int g = pixels[i + 1];
			int b = pixels[i + 2];

			if (r > 200 && g > 200 && b > 200) ++scan.inkPixels;
			if (r < 8 && g < 8 && b > 150 && b < 170) ++scan.untouchedBackgroundPixels;
			if (r > 60 && g < 20 && b < 20) ++scan.redOnlyPixels;
		}

		return scan;
	};

	gl2d::Text text(font, "Hng", 70.0f);
	text.setPosition(gl2d::Vec2(10.0f, 10.0f));
	text.setColor(gl2d::Color::WHITE);

	gl2d::SdfText sdfText(sdfFont, "Hng", 70.0f);
	sdfText.setPosition(gl2d::Vec2(10.0f, 100.0f));
	sdfText.setColor(gl2d::Color::WHITE);

	window.clear(BACKGROUND);
	window.draw(text);
	window.draw(sdfText);
	window.setView(window.getView());
	glFinish();

	std::printf("White text over a blue background, scanned over its whole bounding box:\n");
	gl2d::Vec2 textBounds = text.getLocalBounds().getSize();
	gl2d::Vec2 sdfBounds = sdfText.getLocalBounds().getSize();

	BoxScan textScan = scanBox(10, 10, static_cast<int>(textBounds.x), static_cast<int>(textBounds.y));
	BoxScan sdfScan = scanBox(10, 100, static_cast<int>(sdfBounds.x), static_cast<int>(sdfBounds.y));

	std::printf("  Text    : ink %d, untouched background %d, red-only %d\n",
			textScan.inkPixels, textScan.untouchedBackgroundPixels, textScan.redOnlyPixels);
	std::printf("  SdfText : ink %d, untouched background %d, red-only %d\n",
			sdfScan.inkPixels, sdfScan.untouchedBackgroundPixels, sdfScan.redOnlyPixels);

	check("Text draws white ink", textScan.inkPixels > 50);
	check("Text leaves the background visible between glyphs", textScan.untouchedBackgroundPixels > 50);
	check("Text has no red-only pixel (un-swizzled GL_RED)", textScan.redOnlyPixels == 0);
	check("SdfText draws white ink", sdfScan.inkPixels > 50);
	check("SdfText leaves the background visible between glyphs", sdfScan.untouchedBackgroundPixels > 50);
	check("SdfText has no red-only pixel (un-swizzled GL_RED)", sdfScan.redOnlyPixels == 0);

	std::printf("\n%s\n", failures == 0 ? "PASS: single-channel atlases render identically"
			: "TESTS FAILED");
	return failures == 0 ? 0 : 1;
}
