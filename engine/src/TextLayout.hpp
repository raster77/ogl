#ifndef TEXTLAYOUT_HPP_
#define TEXTLAYOUT_HPP_

#include "gl2d/Rect.hpp"

#include <algorithm>
#include <string>

namespace gl2d {

/**
 * @brief Measures the advance box of a string: widest line by line count, from the origin.
 *
 * Shared by `Text` and `SdfText` so their layout cannot drift apart. `FontType` is `Font` or
 * `SdfFont`: anything with `getLineHeight()`, `getGlyph(char32_t)` returning a pointer to a glyph
 * with an `advance`, and a `BAKED_PIXEL_HEIGHT` constant. A `'\n'` returns the pen to the start of
 * the next line; a codepoint with no glyph is skipped.
 *
 * @param font Font to measure with; must be valid.
 * @param string Text to measure.
 * @param characterSize Height the text is drawn at, in pixels.
 * @return The box `(0, 0, width, height)`; an empty rectangle for an empty string.
 */
template<typename FontType>
FloatRect measureTextBounds(const FontType& font, const std::u32string& string, float characterSize) {
	if (string.empty()) {
		return FloatRect();
	}

	float scale = characterSize / FontType::BAKED_PIXEL_HEIGHT;
	float scaledLineHeight = font.getLineHeight() * scale;

	float penX = 0.0f;
	float maxX = 0.0f;
	float maxY = scaledLineHeight;

	for (char32_t codepoint : string) {
		if (codepoint == U'\n') {
			penX = 0.0f;
			maxY += scaledLineHeight;
			continue;
		}

		const auto* glyph = font.getGlyph(codepoint);
		if (!glyph) {
			continue;
		}

		penX += glyph->advance * scale;
		maxX = std::max(maxX, penX);
	}

	return FloatRect(0.0f, 0.0f, maxX, maxY);
}

} /* namespace gl2d */

#endif /* TEXTLAYOUT_HPP_ */
