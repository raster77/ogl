#include "gl2d/Sprite.hpp"

#include "gl2d/RenderStates.hpp"
#include "gl2d/RenderWindow.hpp"

#include <cstdlib>

namespace gl2d {

namespace {

IntRect wholeTextureRect(const std::shared_ptr<Texture2D>& texture) {
	return texture ? IntRect(0, 0, static_cast<int32_t>(texture->getWidth()),
					static_cast<int32_t>(texture->getHeight()))
			: IntRect();
}

} /* namespace */

Sprite::Sprite() : color(Color::WHITE) {
}

Sprite::Sprite(const std::shared_ptr<Texture2D>& texture) :
		texture(texture), color(Color::WHITE), textureRect(wholeTextureRect(texture)) {
}

void Sprite::setTexture(const std::shared_ptr<Texture2D>& newTexture) {
	texture = newTexture;
	textureRect = wholeTextureRect(texture);
}

const std::shared_ptr<Texture2D>& Sprite::getTexture() const {
	return texture;
}

void Sprite::setTextureRect(const IntRect& rect) {
	textureRect = rect;
}

const IntRect& Sprite::getTextureRect() const {
	return textureRect;
}

FloatRect Sprite::getGlobalBounds() const {
	Vec2 size(static_cast<float>(std::abs(textureRect.width)), static_cast<float>(std::abs(textureRect.height)));

	Vec2 boundsMin, boundsMax;
	transformAabb(getGlobalTransform(), Vec2(0.0f, 0.0f), size, boundsMin, boundsMax);

	return FloatRect(boundsMin.x, boundsMin.y, boundsMax.x - boundsMin.x, boundsMax.y - boundsMin.y);
}

void Sprite::setColor(const Color& newColor) {
	color = newColor;
}

const Color& Sprite::getColor() const {
	return color;
}

void Sprite::draw(RenderWindow& target, const RenderStates& states) const {
	Vec2 size(static_cast<float>(std::abs(textureRect.width)), static_cast<float>(std::abs(textureRect.height)));

	Vec2 texCoordMin(0.0f, 0.0f);
	Vec2 texCoordMax(1.0f, 1.0f);
	if (texture && texture->isValid()) {
		float textureWidth = static_cast<float>(texture->getWidth());
		float textureHeight = static_cast<float>(texture->getHeight());
		texCoordMin = Vec2(static_cast<float>(textureRect.left) / textureWidth,
				static_cast<float>(textureRect.top) / textureHeight);
		texCoordMax = Vec2(static_cast<float>(textureRect.left + textureRect.width) / textureWidth,
				static_cast<float>(textureRect.top + textureRect.height) / textureHeight);
	}

	target.drawQuad(getGlobalTransform(), size, color, texture, states.shader, states.blendMode,
			texCoordMin, texCoordMax);
}

} /* namespace gl2d */
