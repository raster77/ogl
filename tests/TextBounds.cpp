/* engine-cr.md, 4.1 and 4.9.
 *   - 4.1: Text/SdfText had no getGlobalBounds(), although both are Transformable and follow a
 *     parent; getLocalBounds() returned a Vec2 where SFML returns a FloatRect. Both now return a
 *     FloatRect, the global one through getGlobalTransform().
 *   - 4.9: an EXTRA_CODEPOINTS symbol absent from the font advanced by .notdef's width in Font
 *     (stbtt_GetCodepointHMetrics falls back to glyph 0) but by nothing in SdfFont, so the same
 *     string measured differently in Text and SdfText. assets/dejavu-sans.condensed.ttf lacks
 *     U+24D8 'ⓘ' and U+2315 '⌕' (see FontExtraGlyphs.cpp); both must now advance by zero. */
#include "gl2d/Gl2d.hpp"
#include <cmath>
#include <cstdio>
#include <memory>

static int fails = 0;
static void check(const char* what, bool ok) {
	std::printf("  %-72s %s\n", what, ok ? "OK" : "FAIL");
	if (!ok) ++fails;
}

static bool near(float a, float b) {
	return std::fabs(a - b) < 1e-3f;
}

template<typename TextType>
static void checkBounds(const char* label, TextType& text) {
	std::printf("%s:\n", label);
	gl2d::FloatRect local = text.getLocalBounds();
	check("local bounds start at (0, 0)", local.left == 0.0f && local.top == 0.0f);
	check("local bounds are non-empty", local.width > 0.0f && local.height > 0.0f);

	gl2d::RectangleShape parent(gl2d::Vec2(1.0f, 1.0f));
	parent.setPosition(gl2d::Vec2(100.0f, 50.0f));
	parent.setScale(gl2d::Vec2(2.0f, 3.0f));
	text.setPosition(gl2d::Vec2(10.0f, 5.0f));
	text.setParent(&parent);

	gl2d::FloatRect global = text.getGlobalBounds();
	check("global bounds follow the parent's translation and scale",
			near(global.left, 120.0f) && near(global.top, 65.0f) && near(global.width, local.width * 2.0f)
					&& near(global.height, local.height * 3.0f));

	text.setParent(nullptr);
	text.setRotation(90.0f);
	global = text.getGlobalBounds();
	check("a quarter turn swaps the global box's width and height",
			near(global.width, local.height) && near(global.height, local.width));
	text.setRotation(0.0f);
}

int main() {
	gl2d::RenderWindow window(gl2d::WindowProps("TextBounds", 200, 120));
	if (!window.getNativeWindow()) {
		std::printf("SKIP: no OpenGL context available\n");
		return 77;
	}

	auto font = std::make_shared<gl2d::Font>("assets/dejavu-sans.condensed.ttf");
	auto sdfFont = std::make_shared<gl2d::SdfFont>("assets/dejavu-sans.condensed.ttf");
	if (!font->isValid() || !sdfFont->isValid()) {
		std::printf("FAIL: fonts did not load\n");
		return 1;
	}

	gl2d::Text text(font, "Bounds", 40.0f);
	gl2d::SdfText sdfText(sdfFont, "Bounds", 40.0f);
	checkBounds("Text", text);
	checkBounds("SdfText", sdfText);

	gl2d::Text empty;
	check("an empty Text's bounds are the empty rect", empty.getLocalBounds() == gl2d::FloatRect()
			&& empty.getGlobalBounds() == gl2d::FloatRect());

	std::printf("symbols absent from the font:\n");
	for (char32_t missing : { U'ⓘ', U'⌕' }) {
		const gl2d::Font::Glyph* glyph = font->getGlyph(missing);
		const gl2d::SdfFont::Glyph* sdfGlyph = sdfFont->getGlyph(missing);
		check("still registered by both fonts", glyph != nullptr && sdfGlyph != nullptr);
		if (glyph && sdfGlyph) {
			std::printf("  U+%04X advance: Font %.2f, SdfFont %.2f\n", static_cast<unsigned>(missing), glyph->advance,
					sdfGlyph->advance);
			check("zero advance in Font, as in SdfFont", glyph->advance == 0.0f && sdfGlyph->advance == 0.0f);
		}
	}

	text.setString(U"ⓘ⌕");
	sdfText.setString(U"ⓘ⌕");
	check("a string of absent symbols measures zero-wide in Text",
			text.getLocalBounds().width == 0.0f);
	check("... and in SdfText", sdfText.getLocalBounds().width == 0.0f);

	std::printf("%s\n", fails == 0 ? "ALL PASS" : "TESTS FAILED");
	return fails == 0 ? 0 : 1;
}
