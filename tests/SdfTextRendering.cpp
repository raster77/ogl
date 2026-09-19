#include "gl2d/Gl2d.hpp"
#include <glad/gl.h>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>

/* Written while implementing SdfFont/SdfText (see ../new-features.md, "Texte SDF"). Rendering sample
 * points below were picked empirically against assets/Roboto-Regular.ttf's 'H' glyph at
 * characterSize = 160 (a throwaway probe dumped an ASCII render of the window and read off which
 * grid cells land inside the fill, inside the outline-only ring, and in the background) -- the same
 * font-shape-dependence every text pixel test has, documented here so a font swap explains a
 * failure here rather than looking like a renderer regression. */

static int failures = 0;

static void check(const char* what, bool ok) {
	std::printf("  %-64s %s\n", what, ok ? "OK" : "FAIL");
	if (!ok) ++failures;
}

/* glReadPixels' origin is bottom-left; gl2d's is top-left. */
static void expectColor(const char* what, int screenX, int screenY, int windowHeight, int r, int g, int b) {
	unsigned char p[4] = {0, 0, 0, 0};
	glReadPixels(screenX, windowHeight - 1 - screenY, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, p);
	bool ok = std::abs(p[0] - r) < 40 && std::abs(p[1] - g) < 40 && std::abs(p[2] - b) < 40;
	std::printf("  %-64s %3d %3d %3d  (expected %3d %3d %3d)  %s\n", what, p[0], p[1], p[2], r, g, b,
			ok ? "OK" : "FAIL");
	if (!ok) ++failures;
}

static bool rectsOverlap(const gl2d::Vec2& aMin, const gl2d::Vec2& aMax, const gl2d::Vec2& bMin,
		const gl2d::Vec2& bMax) {
	return aMin.x < bMax.x && bMin.x < aMax.x && aMin.y < bMax.y && bMin.y < aMax.y;
}

int main() {
	gl2d::RenderWindow window(gl2d::WindowProps("SdfTextRendering", 200, 200));

	/* Window creation fails with no display (headless CI, no X server); see tests/README.md. */
	if (!window.getNativeWindow()) {
		std::printf("SKIP: no OpenGL context available\n");
		return 77;
	}

	/* --- assets/Fluctuation.otf is a CFF-outline OpenType font ("OTTO"): this vendored
	 * stb_truetype's stbtt_GetGlyphSDF bakes CFF glyphs into garbled block artifacts instead of
	 * letterforms (verified by comparing against a genuine TrueType bake), even though the same file
	 * rasterizes fine through Font's stbtt_BakeFontBitmap (a different code path). SdfFont rejects it
	 * outright rather than silently baking broken glyphs -- this also regression-tests a latent bug
	 * shared with Font::getGlyph: indexing glyphs[] by codepoint offset alone, without checking
	 * against the vector's actual (possibly still-empty) size, read out of bounds on a font that
	 * failed to load. --- */
	std::printf("CFF font rejection (assets/Fluctuation.otf, \"OTTO\"):\n");
	auto cffFont = std::make_shared<gl2d::SdfFont>("assets/Fluctuation.otf");
	check("SdfFont rejects a CFF-outline font", !cffFont->isValid());
	check("getGlyph is nullptr on a rejected font, not out-of-bounds", cffFont->getGlyph('H') == nullptr);
	check("getTexture is empty on a rejected font", cffFont->getTexture() == nullptr);
	check("getShader is empty on a rejected font", cffFont->getShader() == nullptr);

	std::printf("The same file still bakes fine as a bitmap Font (a different code path, no CFF bug):\n");
	auto bitmapFont = std::make_shared<gl2d::Font>("assets/Fluctuation.otf");
	check("Font::isValid on the same file", bitmapFont->isValid());

	/* --- assets/Roboto-Regular.ttf is a genuine TrueType (glyf-outline) font: SdfFont bakes it
	 * cleanly, so this is where the actual SDF rendering pipeline gets exercised. --- */
	auto font = std::make_shared<gl2d::SdfFont>("assets/Roboto-Regular.ttf");
	check("SdfFont loads and bakes a TrueType font", font->isValid());
	if (!font->isValid()) {
		std::printf("\nTESTS FAILED\n");
		return 1;
	}

	std::printf("Atlas packing:\n");
	const gl2d::SdfFont::Glyph* narrowGlyph = font->getGlyph('I');
	const gl2d::SdfFont::Glyph* wideGlyph = font->getGlyph('W');
	check("'I' glyph baked with a non-empty atlas rect",
			narrowGlyph != nullptr && narrowGlyph->texCoordMax.x > narrowGlyph->texCoordMin.x &&
					narrowGlyph->texCoordMax.y > narrowGlyph->texCoordMin.y);
	check("'W' glyph baked with a non-empty atlas rect",
			wideGlyph != nullptr && wideGlyph->texCoordMax.x > wideGlyph->texCoordMin.x &&
					wideGlyph->texCoordMax.y > wideGlyph->texCoordMin.y);
	check("'I' and 'W' don't share the same atlas rect",
			!rectsOverlap(narrowGlyph->texCoordMin, narrowGlyph->texCoordMax, wideGlyph->texCoordMin,
					wideGlyph->texCoordMax));
	check("'é' (Latin-1 Supplement) is baked", font->getGlyph(U'é') != nullptr);
	check("codepoint past Latin-1 Supplement returns nullptr", font->getGlyph(U'Ā') == nullptr);

	std::printf("Local bounds:\n");
	gl2d::SdfText text(font, "H", 160.0f);
	gl2d::Vec2 bounds = text.getLocalBounds().getSize();
	float scale = 160.0f / gl2d::SdfFont::BAKED_PIXEL_HEIGHT;
	check("width matches 'H' advance * scale",
			std::fabs(bounds.x - font->getGlyph('H')->advance * scale) < 1.0f);
	check("height matches line height * scale", std::fabs(bounds.y - font->getLineHeight() * scale) < 1.0f);

	/* --- Rendering: the same 'H', drawn with and without an outline. Sample points below were read
	 * off an ASCII dump of the actual framebuffer (see file header) -- (15, 50) sits well inside the
	 * left stroke's fill, (5, 35) sits in the outline-only ring just outside it, (150, 10) is far
	 * enough from the glyph to stay background in every case. --- */
	std::printf("Rendering, no outline (default state):\n");
	window.clear(gl2d::Color::BLACK);
	window.draw(text);
	window.setView(window.getView());
	expectColor("fill pixel is opaque white", 15, 50, 200, 255, 255, 255);
	expectColor("just-outside-fill pixel is background (no outline)", 5, 35, 200, 0, 0, 0);
	expectColor("far pixel is background", 150, 10, 200, 0, 0, 0);

	std::printf("Rendering, with a red outline:\n");
	text.setOutlineColor(gl2d::Color::RED);
	text.setOutlineThickness(3.0f);
	window.clear(gl2d::Color::BLACK);
	window.draw(text);
	window.setView(window.getView());
	expectColor("fill pixel stays opaque white", 15, 50, 200, 255, 255, 255);
	expectColor("just-outside-fill pixel is now the outline color", 5, 35, 200, 255, 0, 0);
	expectColor("far pixel is still background", 150, 10, 200, 0, 0, 0);

	std::printf("\n%s\n", failures == 0 ? "ALL PASS" : "TESTS FAILED");
	return failures == 0 ? 0 : 1;
}
