#include "gl2d/NinePatchSprite.hpp"

#include "gl2d/RenderStates.hpp"
#include "gl2d/RenderWindow.hpp"

#include <array>

namespace gl2d {

namespace {

IntRect wholeTextureRect(const std::shared_ptr<Texture2D>& texture) {
	return texture ? IntRect(0, 0, static_cast<int32_t>(texture->getWidth()),
					static_cast<int32_t>(texture->getHeight()))
			: IntRect();
}

Vec2 rectSize(const IntRect& rect) {
	return Vec2(static_cast<float>(rect.width), static_cast<float>(rect.height));
}

int32_t clampNonNegative(int32_t value) {
	return value < 0 ? 0 : value;
}

} /* namespace */

NinePatchSprite::NinePatchSprite() :
		color(Color::WHITE), borderLeft(0), borderTop(0), borderRight(0), borderBottom(0) {
}

NinePatchSprite::NinePatchSprite(const std::shared_ptr<Texture2D>& texture) :
		texture(texture), color(Color::WHITE), textureRect(wholeTextureRect(texture)),
		size(rectSize(textureRect)), borderLeft(0), borderTop(0), borderRight(0), borderBottom(0) {
}

void NinePatchSprite::setTexture(const std::shared_ptr<Texture2D>& newTexture) {
	texture = newTexture;
	textureRect = wholeTextureRect(texture);
	size = rectSize(textureRect);
	borderLeft = 0;
	borderTop = 0;
	borderRight = 0;
	borderBottom = 0;
}

const std::shared_ptr<Texture2D>& NinePatchSprite::getTexture() const {
	return texture;
}

void NinePatchSprite::setTextureRect(const IntRect& rect) {
	textureRect = rect;
}

const IntRect& NinePatchSprite::getTextureRect() const {
	return textureRect;
}

void NinePatchSprite::setBorder(int32_t left, int32_t top, int32_t right, int32_t bottom) {
	borderLeft = clampNonNegative(left);
	borderTop = clampNonNegative(top);
	borderRight = clampNonNegative(right);
	borderBottom = clampNonNegative(bottom);
}

void NinePatchSprite::setBorder(int32_t uniformBorder) {
	setBorder(uniformBorder, uniformBorder, uniformBorder, uniformBorder);
}

int32_t NinePatchSprite::getBorderLeft() const {
	return borderLeft;
}

int32_t NinePatchSprite::getBorderTop() const {
	return borderTop;
}

int32_t NinePatchSprite::getBorderRight() const {
	return borderRight;
}

int32_t NinePatchSprite::getBorderBottom() const {
	return borderBottom;
}

void NinePatchSprite::setSize(const Vec2& newSize) {
	size = newSize;
}

const Vec2& NinePatchSprite::getSize() const {
	return size;
}

FloatRect NinePatchSprite::getGlobalBounds() const {
	Vec2 boundsMin, boundsMax;
	transformAabb(getGlobalTransform(), Vec2(0.0f, 0.0f), size, boundsMin, boundsMax);

	return FloatRect(boundsMin.x, boundsMin.y, boundsMax.x - boundsMin.x, boundsMax.y - boundsMin.y);
}

void NinePatchSprite::setColor(const Color& newColor) {
	color = newColor;
}

const Color& NinePatchSprite::getColor() const {
	return color;
}

void NinePatchSprite::draw(RenderWindow& target, const RenderStates& states) const {
	if (!texture || !texture->isValid()) {
		return;
	}

	float rectWidth = static_cast<float>(textureRect.width);
	float rectHeight = static_cast<float>(textureRect.height);
	if (rectWidth <= 0.0f || rectHeight <= 0.0f) {
		return;
	}

	/* Corners keep their source texel size in the destination too; if the requested size is smaller
	 * than the border sum on an axis, scale both insets on that axis down proportionally rather than
	 * letting them overlap -- the same clamp real 9-slice implementations apply. */
	float left = static_cast<float>(borderLeft);
	float top = static_cast<float>(borderTop);
	float right = static_cast<float>(borderRight);
	float bottom = static_cast<float>(borderBottom);

	if (left + right > size.x && left + right > 0.0f) {
		float scale = size.x / (left + right);
		left *= scale;
		right *= scale;
	}
	if (top + bottom > size.y && top + bottom > 0.0f) {
		float scale = size.y / (top + bottom);
		top *= scale;
		bottom *= scale;
	}

	std::array<float, 3> destX = { 0.0f, left, size.x - right };
	std::array<float, 3> destWidth = { left, size.x - left - right, right };
	std::array<float, 3> destY = { 0.0f, top, size.y - bottom };
	std::array<float, 3> destHeight = { top, size.y - top - bottom, bottom };

	std::array<float, 3> srcX = { 0.0f, static_cast<float>(borderLeft), rectWidth - static_cast<float>(borderRight) };
	std::array<float, 3> srcWidth = { static_cast<float>(borderLeft),
			rectWidth - static_cast<float>(borderLeft) - static_cast<float>(borderRight),
			static_cast<float>(borderRight) };
	std::array<float, 3> srcY = { 0.0f, static_cast<float>(borderTop), rectHeight - static_cast<float>(borderBottom) };
	std::array<float, 3> srcHeight = { static_cast<float>(borderTop),
			rectHeight - static_cast<float>(borderTop) - static_cast<float>(borderBottom),
			static_cast<float>(borderBottom) };

	float textureWidth = static_cast<float>(texture->getWidth());
	float textureHeight = static_cast<float>(texture->getHeight());

	Mat4 transform = getGlobalTransform();

	for (int row = 0; row < 3; ++row) {
		if (destHeight[row] <= 0.0f || srcHeight[row] <= 0.0f) {
			continue;
		}
		for (int col = 0; col < 3; ++col) {
			if (destWidth[col] <= 0.0f || srcWidth[col] <= 0.0f) {
				continue;
			}

			Vec2 cellSize(destWidth[col], destHeight[row]);
			Mat4 cellTransform = Mat4::translatedBy(transform, Vec2(destX[col], destY[row]));

			Vec2 texCoordMin((static_cast<float>(textureRect.left) + srcX[col]) / textureWidth,
					(static_cast<float>(textureRect.top) + srcY[row]) / textureHeight);
			Vec2 texCoordMax(
					(static_cast<float>(textureRect.left) + srcX[col] + srcWidth[col]) / textureWidth,
					(static_cast<float>(textureRect.top) + srcY[row] + srcHeight[row]) / textureHeight);

			target.drawQuad(cellTransform, cellSize, color, texture, states.shader, states.blendMode,
					texCoordMin, texCoordMax);
		}
	}
}

} /* namespace gl2d */
