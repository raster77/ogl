#include "gl2d/Gl2d.hpp"
#include <glad/gl.h>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <set>
#include <vector>

/* Written while adding Font::EXTRA_CODEPOINTS (arrows, triangles, checkbox/star/warning/gear/search
 * icons, and a few math operators, baked individually alongside the FIRST_CODEPOINT/CODEPOINT_COUNT
 * Latin-1 range, into the atlas rows stbtt_BakeFontBitmap left unused -- see Font.cpp).
 *
 * Run against two fonts, because whether one of these symbols actually shows ink depends entirely
 * on what the loaded font contains, verified independently via stbtt_FindGlyphIndex against each:
 * assets/Roboto-Regular.ttf (the TrueType font SdfTextRendering.cpp and CanvasApi.cpp already bake
 * against) only has an outline for '•', '−', '≤', '≥' and '≠' -- the rest resolve straight to glyph
 * 0, ".notdef", which is empty in this particular font rather than the usual tofu box. That isn't a
 * bug in the baking code: it's the same "codepoint has no ink" case Font already handles for e.g.
 * ' ' in the main range, just discovered here for a whole assortment of icon/symbol blocks rather
 * than one character. assets/dejavu-sans.condensed.ttf, added specifically to supply these icons,
 * covers 23 of the 25 -- missing only 'ⓘ' (U+24D8) and '⌕' (U+2315).
 *
 * That two-symbol gap is what this test's DejaVu block actually caught a real bug on: unlike
 * Roboto's .notdef, DejaVu's is a visible placeholder box, and Font.cpp originally called
 * stbtt_GetCodepointBitmap for every EXTRA_CODEPOINTS entry unconditionally -- which silently
 * rasterizes that box for a codepoint the font doesn't have, rather than nothing. 'ⓘ' and '⌕' baked
 * as two identically-sized, identically-shaped tofu glyphs instead of getting skipped, so this
 * block's "ink presence matches this font's actual glyph coverage" check failed until Font.cpp
 * started checking stbtt_FindGlyphIndex first. Roboto's block doesn't exercise this path (its
 * .notdef is empty either way), so the DejaVu block is the one keeping it fixed. */

static int failures = 0;

static void check(const char* what, bool ok) {
	std::printf("  %-72s %s\n", what, ok ? "OK" : "FAIL");
	if (!ok) ++failures;
}

static bool rectsOverlap(const gl2d::Vec2& aMin, const gl2d::Vec2& aMax, const gl2d::Vec2& bMin,
		const gl2d::Vec2& bMax) {
	return aMin.x < bMax.x && bMin.x < aMax.x && aMin.y < bMax.y && bMin.y < aMax.y;
}

static bool regionHasInk(int x0, int y0, int x1, int y1, int h, int bgR, int bgG, int bgB) {
	int width = x1 - x0;
	int height = y1 - y0;
	if (width <= 0 || height <= 0) {
		return false;
	}

	std::vector<unsigned char> pixels(static_cast<std::size_t>(width) * height * 4);
	glReadPixels(x0, h - y1, width, height, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
	for (std::size_t i = 0; i < pixels.size(); i += 4) {
		if (pixels[i] != bgR || pixels[i + 1] != bgG || pixels[i + 2] != bgB) {
			return true;
		}
	}
	return false;
}

/**
 * Loads `path`, checks every EXTRA_CODEPOINTS entry resolves to a valid glyph with ink presence
 * matching `withInk`, checks the inked ones don't share an atlas rect or collide with the Latin-1
 * range, and renders `renderProbe` through Text to confirm it actually puts ink on screen.
 */
static void testFont(const char* label, const std::string& path, const std::set<char32_t>& withInk,
		char32_t renderProbe, gl2d::RenderWindow& window) {
	std::printf("%s (%s):\n", label, path.c_str());

	auto font = std::make_shared<gl2d::Font>(path);
	check("loads and bakes", font->isValid());
	if (!font->isValid()) {
		return;
	}

	std::vector<const gl2d::Font::Glyph*> inkedGlyphs;
	bool allResolved = true;
	bool allMatchInkExpectation = true;
	for (uint32_t i = 0; i < gl2d::Font::EXTRA_CODEPOINT_COUNT; ++i) {
		char32_t codepoint = gl2d::Font::EXTRA_CODEPOINTS[i];
		const gl2d::Font::Glyph* glyph = font->getGlyph(codepoint);
		if (glyph == nullptr) {
			allResolved = false;
			continue;
		}

		bool hasInk = glyph->size.x > 0.0f && glyph->size.y > 0.0f;
		if (hasInk != (withInk.count(codepoint) > 0)) {
			allMatchInkExpectation = false;
		}
		if (hasInk) {
			inkedGlyphs.push_back(glyph);
		}
	}
	check("getGlyph is non-null for all of EXTRA_CODEPOINTS", allResolved);
	check("ink presence matches this font's actual glyph coverage", allMatchInkExpectation);
	check("inked-symbol count matches expectation", inkedGlyphs.size() == withInk.size());

	bool anyOverlap = false;
	for (std::size_t i = 0; i < inkedGlyphs.size(); ++i) {
		for (std::size_t j = i + 1; j < inkedGlyphs.size(); ++j) {
			if (rectsOverlap(inkedGlyphs[i]->texCoordMin, inkedGlyphs[i]->texCoordMax, inkedGlyphs[j]->texCoordMin,
						inkedGlyphs[j]->texCoordMax)) {
				anyOverlap = true;
			}
		}
	}
	check("no two inked extra symbols share an atlas rect", !anyOverlap);

	const gl2d::Font::Glyph* aGlyph = font->getGlyph('A');
	check("'A' (ASCII) is still baked", aGlyph != nullptr);
	check("'é' (Latin-1 Supplement) is still baked", font->getGlyph(U'é') != nullptr);
	check("codepoint past Latin-1 Supplement, not an extra symbol, still returns nullptr",
			font->getGlyph(U'Ā') == nullptr);
	check("a symbol outside EXTRA_CODEPOINTS still returns nullptr", font->getGlyph(U'❤') == nullptr);
	if (!inkedGlyphs.empty()) {
		check("an inked extra symbol's atlas rect doesn't collide with 'A''s",
				!rectsOverlap(inkedGlyphs[0]->texCoordMin, inkedGlyphs[0]->texCoordMax, aGlyph->texCoordMin,
						aGlyph->texCoordMax));
	}

	gl2d::Text text(font, std::u32string(1, renderProbe), 80.0f);
	gl2d::Vec2 bounds = text.getLocalBounds().getSize();
	check("render probe has non-zero local bounds", bounds.x > 0.0f && bounds.y > 0.0f);

	window.clear(gl2d::Color::BLACK);
	window.draw(text);
	/* Forces the batch out without display(), which would swap the buffer being read back. */
	window.setView(window.getView());
	glFinish();

	check("ink appears in the render probe's bounding box",
			regionHasInk(0, 0, static_cast<int>(bounds.x), static_cast<int>(bounds.y), 120, 0, 0, 0));
	check("background stays black well to the right of it",
			!regionHasInk(160, 0, 200, static_cast<int>(bounds.y), 120, 0, 0, 0));

	std::printf("\n");
}

int main() {
	gl2d::RenderWindow window(gl2d::WindowProps("FontExtraGlyphs", 200, 120));

	/* Window creation fails with no display (headless CI, no X server); see tests/README.md. */
	if (!window.getNativeWindow()) {
		std::printf("SKIP: no OpenGL context available\n");
		return 77;
	}

	testFont("Roboto-Regular: only the math/punctuation subset has ink", "assets/Roboto-Regular.ttf",
			{ U'•', U'−', U'≤', U'≥', U'≠' }, U'≠', window);

	testFont("DejaVu Sans Condensed: has the actual UI icons ('▲''⚙'...)",
			"assets/dejavu-sans.condensed.ttf",
			{ U'▲', U'▼', U'◀', U'▶', U'←', U'→', U'↑', U'↓', U'↻', U'↺', U'✓', U'✗', U'⚠', U'⚙', U'★', U'☆',
					U'☑', U'☐', U'•', U'−', U'≤', U'≥', U'≠' },
			U'⚙', window);

	std::printf("%s\n", failures == 0 ? "ALL PASS" : "TESTS FAILED");
	return failures == 0 ? 0 : 1;
}
