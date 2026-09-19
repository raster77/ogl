#include "gl2d/Gl2d.hpp"
#include <glad/gl.h>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <set>
#include <vector>

/* Written while adding SdfFont::EXTRA_CODEPOINTS, the SDF-path counterpart of
 * Font::EXTRA_CODEPOINTS (see FontExtraGlyphs.cpp) -- the same set of arrows, checkbox/star/
 * warning/gear/search icons and math operators, baked here as SDF glyphs into the same shelf
 * packer that already lays out SdfFont's main FIRST_CODEPOINT/CODEPOINT_COUNT range, rather than
 * into a stbtt_BakeFontBitmap leftover row (SdfFont has no such call).
 *
 * Run against the same two fonts as FontExtraGlyphs.cpp, for the same reason: whether a symbol
 * actually shows ink depends entirely on the loaded font, verified independently via
 * stbtt_FindGlyphIndex. assets/Roboto-Regular.ttf only has an outline for '•', '−', '≤', '≥' and
 * '≠'; assets/dejavu-sans.condensed.ttf covers 23 of the 25, missing only 'ⓘ' (U+24D8) and '⌕'
 * (U+2315) -- identical ink sets to FontExtraGlyphs.cpp, since both classes bake the same font
 * files through the same stbtt_FindGlyphIndex guard, just via stbtt_GetCodepointSDF instead of
 * stbtt_GetCodepointBitmap. */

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
 * range, and renders `renderProbe` through SdfText to confirm it actually puts ink on screen.
 */
static void testFont(const char* label, const std::string& path, const std::set<char32_t>& withInk,
		char32_t renderProbe, gl2d::RenderWindow& window) {
	std::printf("%s (%s):\n", label, path.c_str());

	auto font = std::make_shared<gl2d::SdfFont>(path);
	check("loads and bakes", font->isValid());
	if (!font->isValid()) {
		return;
	}

	std::vector<const gl2d::SdfFont::Glyph*> inkedGlyphs;
	bool allResolved = true;
	bool allMatchInkExpectation = true;
	for (uint32_t i = 0; i < gl2d::SdfFont::EXTRA_CODEPOINT_COUNT; ++i) {
		char32_t codepoint = gl2d::SdfFont::EXTRA_CODEPOINTS[i];
		const gl2d::SdfFont::Glyph* glyph = font->getGlyph(codepoint);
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

	const gl2d::SdfFont::Glyph* aGlyph = font->getGlyph('A');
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

	gl2d::SdfText text(font, std::u32string(1, renderProbe), 80.0f);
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
	gl2d::RenderWindow window(gl2d::WindowProps("SdfFontExtraGlyphs", 200, 120));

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
