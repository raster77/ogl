#include "gl2d/SdfText.hpp"

#include "gl2d/RenderStates.hpp"
#include "gl2d/RenderWindow.hpp"
#include "gl2d/Utf8.hpp"

#include <algorithm>

namespace gl2d {

SdfText::SdfText() :
		characterSize(30.0f), color(Color::WHITE), outlineColor(Color::NO_COLOR), outlineThickness(0.0f) {
}

SdfText::SdfText(const std::shared_ptr<SdfFont>& font, const std::string& string, float characterSize) :
		font(font), string(decodeUtf8(string)), characterSize(characterSize), color(Color::WHITE),
		outlineColor(Color::NO_COLOR), outlineThickness(0.0f) {
}

SdfText::SdfText(const std::shared_ptr<SdfFont>& font, const std::u32string& string, float characterSize) :
		font(font), string(string), characterSize(characterSize), color(Color::WHITE),
		outlineColor(Color::NO_COLOR), outlineThickness(0.0f) {
}

void SdfText::setFont(const std::shared_ptr<SdfFont>& newFont) {
	font = newFont;
}

const std::shared_ptr<SdfFont>& SdfText::getFont() const {
	return font;
}

void SdfText::setString(const std::string& newString) {
	string = decodeUtf8(newString);
}

void SdfText::setString(const std::u32string& newString) {
	string = newString;
}

const std::u32string& SdfText::getString() const {
	return string;
}

void SdfText::setCharacterSize(float newCharacterSize) {
	characterSize = newCharacterSize;
}

float SdfText::getCharacterSize() const {
	return characterSize;
}

void SdfText::setColor(const Color& newColor) {
	color = newColor;
}

const Color& SdfText::getColor() const {
	return color;
}

void SdfText::setOutlineColor(const Color& newColor) {
	outlineColor = newColor;
}

const Color& SdfText::getOutlineColor() const {
	return outlineColor;
}

void SdfText::setOutlineThickness(float newThickness) {
	outlineThickness = std::max(newThickness, 0.0f);
}

float SdfText::getOutlineThickness() const {
	return outlineThickness;
}

FloatRect SdfText::getLocalBounds() const {
	if (!font || !font->isValid() || string.empty()) {
		return FloatRect();
	}

	float scale = characterSize / SdfFont::BAKED_PIXEL_HEIGHT;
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

		const SdfFont::Glyph* glyph = font->getGlyph(codepoint);
		if (!glyph) {
			continue;
		}

		penX += glyph->advance * scale;
		maxX = std::max(maxX, penX);
	}

	return FloatRect(0.0f, 0.0f, maxX, maxY);
}

FloatRect SdfText::getGlobalBounds() const {
	FloatRect local = getLocalBounds();

	Vec2 boundsMin, boundsMax;
	transformAabb(getGlobalTransform(), local.getPosition(), local.getPosition() + local.getSize(), boundsMin,
			boundsMax);

	return FloatRect::fromMinMax(boundsMin, boundsMax);
}

void SdfText::draw(RenderWindow& target, const RenderStates& states) const {
	if (!font || !font->isValid()) {
		return;
	}

	/* An invalid custom shader falls back to the font's, not to nothing: passed on as-is, drawQuad
	 * would use RenderWindow's default shader instead, which reads the distance atlas as coverage and
	 * draws blurry halos where the glyphs should be. */
	bool useCustomShader = states.shader && states.shader->isValid();
	const std::shared_ptr<Shader>& shader = useCustomShader ? states.shader : font->getShader();
	if (!useCustomShader) {
		/* Font's own SDF shader, guaranteed to declare these two uniforms -- a caller-supplied
		 * shader isn't, so the outline is skipped for it rather than spamming a "uniform not found"
		 * log for every shader that doesn't opt into the outline contract. */
		shader->setFloat4("u_OutlineColor", outlineColor.toVec4());
		shader->setFloat("u_OutlineWidth", outlineThickness * SdfFont::PIXEL_DIST_SCALE / 255.0f);
	}

	float scale = characterSize / SdfFont::BAKED_PIXEL_HEIGHT;
	Vec2 pen(0.0f, font->getAscent() * scale);

	Mat4 transform = getGlobalTransform();

	for (char32_t codepoint : string) {
		if (codepoint == U'\n') {
			pen.x = 0.0f;
			pen.y += font->getLineHeight() * scale;
			continue;
		}

		const SdfFont::Glyph* glyph = font->getGlyph(codepoint);
		if (!glyph) {
			continue;
		}

		Vec2 topLeft = pen + glyph->bearing * scale;
		Vec2 size = glyph->size * scale;

		Mat4 glyphTransform = Mat4::translatedBy(transform, topLeft);
		target.drawQuad(glyphTransform, size, color, font->getTexture(), shader, states.blendMode,
				glyph->texCoordMin, glyph->texCoordMax);

		pen.x += glyph->advance * scale;
	}
}

} /* namespace gl2d */
