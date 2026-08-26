#include "gl2d/Text.hpp"

#include "gl2d/RenderStates.hpp"
#include "gl2d/RenderWindow.hpp"

#include <algorithm>

namespace gl2d {

namespace {

/**
 * @brief Decodes a UTF-8 byte string into Unicode codepoints.
 *
 * A malformed sequence (a stray continuation byte, an invalid leading byte, or one truncated at the
 * end of the string) is skipped one byte at a time rather than propagated as an aberrant codepoint --
 * `char` is signed on both MSVC and GCC/x86, so treating bytes as plain `char32_t` (the previous
 * behaviour) turned any byte above 0x7F into a huge negative-cast value that `Font::getGlyph` would
 * always reject, silently dropping every non-ASCII character.
 *
 * @param utf8 UTF-8 encoded string.
 * @return The decoded codepoints, in order.
 */
std::u32string decodeUtf8(const std::string& utf8) {
	std::u32string result;
	result.reserve(utf8.size());

	std::size_t i = 0;
	while (i < utf8.size()) {
		unsigned char leadByte = static_cast<unsigned char>(utf8[i]);

		char32_t codepoint = 0;
		std::size_t continuationCount = 0;
		if ((leadByte & 0x80) == 0x00) {
			codepoint = leadByte;
			continuationCount = 0;
		} else if ((leadByte & 0xE0) == 0xC0) {
			codepoint = leadByte & 0x1F;
			continuationCount = 1;
		} else if ((leadByte & 0xF0) == 0xE0) {
			codepoint = leadByte & 0x0F;
			continuationCount = 2;
		} else if ((leadByte & 0xF8) == 0xF0) {
			codepoint = leadByte & 0x07;
			continuationCount = 3;
		} else {
			++i;
			continue;
		}

		if (i + continuationCount >= utf8.size()) {
			break;
		}

		bool valid = true;
		for (std::size_t j = 1; j <= continuationCount; ++j) {
			unsigned char continuationByte = static_cast<unsigned char>(utf8[i + j]);
			if ((continuationByte & 0xC0) != 0x80) {
				valid = false;
				break;
			}
			codepoint = (codepoint << 6) | (continuationByte & 0x3F);
		}

		if (!valid) {
			++i;
			continue;
		}

		result.push_back(codepoint);
		i += continuationCount + 1;
	}

	return result;
}

} /* namespace */

Text::Text() : characterSize(30.0f), color(Color::WHITE) {
}

Text::Text(const std::shared_ptr<Font>& font, const std::string& string, float characterSize) :
		font(font), string(decodeUtf8(string)), characterSize(characterSize), color(Color::WHITE) {
}

Text::Text(const std::shared_ptr<Font>& font, const std::u32string& string, float characterSize) :
		font(font), string(string), characterSize(characterSize), color(Color::WHITE) {
}

void Text::setFont(const std::shared_ptr<Font>& newFont) {
	font = newFont;
}

const std::shared_ptr<Font>& Text::getFont() const {
	return font;
}

void Text::setString(const std::string& newString) {
	string = decodeUtf8(newString);
}

void Text::setString(const std::u32string& newString) {
	string = newString;
}

const std::u32string& Text::getString() const {
	return string;
}

void Text::setCharacterSize(float newCharacterSize) {
	characterSize = newCharacterSize;
}

float Text::getCharacterSize() const {
	return characterSize;
}

void Text::setColor(const Color& newColor) {
	color = newColor;
}

const Color& Text::getColor() const {
	return color;
}

Vec2 Text::getLocalBounds() const {
	if (!font || !font->isValid() || string.empty()) {
		return Vec2();
	}

	float scale = characterSize / Font::BAKED_PIXEL_HEIGHT;
	float scaledLineHeight = font->getLineHeight() * scale;

	float penX = 0.0f;
	float maxX = 0.0f;
	float maxY = scaledLineHeight;

	for (char32_t codepoint : string) {
		if (codepoint == U'\n') {
			penX = 0.0f;
			maxY += scaledLineHeight;
			continue;
		}

		const Font::Glyph* glyph = font->getGlyph(codepoint);
		if (!glyph) {
			continue;
		}

		penX += glyph->advance * scale;
		maxX = std::max(maxX, penX);
	}

	return Vec2(maxX, maxY);
}

void Text::draw(RenderWindow& target, const RenderStates& states) const {
	if (!font || !font->isValid()) {
		return;
	}

	float scale = characterSize / Font::BAKED_PIXEL_HEIGHT;
	Vec2 pen(0.0f, font->getAscent() * scale);

	const Mat4& transform = getTransform();

	for (char32_t codepoint : string) {
		if (codepoint == U'\n') {
			pen.x = 0.0f;
			pen.y += font->getLineHeight() * scale;
			continue;
		}

		const Font::Glyph* glyph = font->getGlyph(codepoint);
		if (!glyph) {
			continue;
		}

		Vec2 topLeft = pen + glyph->bearing * scale;
		Vec2 size = glyph->size * scale;

		Mat4 glyphTransform = transform * Mat4::translate(Vec3(topLeft, 0.0f));
		target.drawQuad(glyphTransform, size, color, font->getTexture(), states.shader,
				states.blendMode, glyph->texCoordMin, glyph->texCoordMax);

		pen.x += glyph->advance * scale;
	}
}

} /* namespace gl2d */
