#include "gl2d/Text.hpp"

#include "gl2d/RenderStates.hpp"
#include "gl2d/RenderWindow.hpp"
#include "gl2d/Utf8.hpp"

#include "TextLayout.hpp"

#include <algorithm>

namespace gl2d {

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

FloatRect Text::getLocalBounds() const {
	if (!font || !font->isValid() || string.empty()) {
		return FloatRect();
	}

	return measureTextBounds(*font, string, characterSize);
}

FloatRect Text::getGlobalBounds() const {
	FloatRect local = getLocalBounds();

	Vec2 boundsMin, boundsMax;
	transformAabb(getGlobalTransform(), local.getPosition(), local.getPosition() + local.getSize(), boundsMin,
			boundsMax);

	return FloatRect::fromMinMax(boundsMin, boundsMax);
}

void Text::draw(RenderWindow& target, const RenderStates& states) const {
	if (!font || !font->isValid()) {
		return;
	}

	float scale = characterSize / Font::BAKED_PIXEL_HEIGHT;
	Vec2 pen(0.0f, font->getAscent() * scale);

	Mat4 transform = getGlobalTransform();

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

		/* An outline-less glyph (a space) has nothing to draw, only an advance. */
		if (glyph->size.x != 0.0f && glyph->size.y != 0.0f) {
			Vec2 topLeft = pen + glyph->bearing * scale;
			Vec2 size = glyph->size * scale;

			Mat4 glyphTransform = Mat4::translatedBy(transform, topLeft);
			target.drawQuad(glyphTransform, size, color, font->getTexture(), states.shader,
					states.blendMode, glyph->texCoordMin, glyph->texCoordMax);
		}

		pen.x += glyph->advance * scale;
	}
}

} /* namespace gl2d */
