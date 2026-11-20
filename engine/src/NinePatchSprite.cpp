#include "gl2d/NinePatchSprite.hpp"

#include "gl2d/RenderStates.hpp"
#include "gl2d/RenderWindow.hpp"

#include <algorithm>
#include <array>

namespace gl2d {

namespace {

IntRect wholeTextureRect(const std::shared_ptr<Texture2D>& texture) {
	return texture ? texture->getBounds() : IntRect();
}

Vec2 rectSize(const IntRect& rect) {
	return Vec2(static_cast<float>(rect.width), static_cast<float>(rect.height));
}

int32_t clampNonNegative(int32_t value) {
	return value < 0 ? 0 : value;
}

/* Scales two opposite insets down proportionally when they add up to more than the span between
 * them, so they meet instead of overlapping -- the same clamp real 9-slice implementations apply. */
void shrinkInsetsToFit(float& first, float& second, float span) {
	if (first + second > span && first + second > 0.0f) {
		first *= span / (first + second);
		/* Derived rather than scaled too, so that span - first - second -- the middle cell's size,
		 * as draw() computes it -- lands on exactly 0 instead of a rounding-error sliver that would
		 * stretch one column of border texels across the whole middle. */
		second = span - first;
	}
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

	return FloatRect::fromMinMax(boundsMin, boundsMax);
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

	/* Source insets first, against textureRect: setBorder can't clamp them there, since the rect can
	 * change afterwards. Left alone, a border sum wider than the rect makes srcX[2] negative, and the
	 * right column samples *left* of textureRect -- the neighboring frame, in an atlas. */
	float srcLeft = static_cast<float>(borderLeft);
	float srcTop = static_cast<float>(borderTop);
	float srcRight = static_cast<float>(borderRight);
	float srcBottom = static_cast<float>(borderBottom);
	shrinkInsetsToFit(srcLeft, srcRight, rectWidth);
	shrinkInsetsToFit(srcTop, srcBottom, rectHeight);

	/* Corners keep their source texel size in the destination too; if the requested size is smaller
	 * than the border sum on an axis, both insets on that axis shrink the same way again. */
	float left = srcLeft;
	float top = srcTop;
	float right = srcRight;
	float bottom = srcBottom;
	shrinkInsetsToFit(left, right, size.x);
	shrinkInsetsToFit(top, bottom, size.y);

	std::array<float, 3> destX = { 0.0f, left, size.x - right };
	std::array<float, 3> destWidth = { left, size.x - left - right, right };
	std::array<float, 3> destY = { 0.0f, top, size.y - bottom };
	std::array<float, 3> destHeight = { top, size.y - top - bottom, bottom };

	std::array<float, 3> srcX = { 0.0f, srcLeft, rectWidth - srcRight };
	std::array<float, 3> srcWidth = { srcLeft, rectWidth - srcLeft - srcRight, srcRight };
	std::array<float, 3> srcY = { 0.0f, srcTop, rectHeight - srcBottom };
	std::array<float, 3> srcHeight = { srcTop, rectHeight - srcTop - srcBottom, srcBottom };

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

			/* With linear filtering, a cell edge that lies exactly on a border boundary blends half a
			 * texel of the neighboring cell in once the cell is scaled. Pull the internal edges in by half
			 * a texel (never past the cell's middle) for a scaled cell; an unscaled one samples at texel
			 * centers already and must stay exact. */
			float insetLeft = 0.0f, insetRight = 0.0f, insetTop = 0.0f, insetBottom = 0.0f;
			if (texture->isSmooth()) {
				float insetX = std::min(0.5f, srcWidth[col] * 0.25f);
				float insetY = std::min(0.5f, srcHeight[row] * 0.25f);
				bool scaledX = destWidth[col] != srcWidth[col];
				bool scaledY = destHeight[row] != srcHeight[row];
				insetLeft = (col > 0 && scaledX) ? insetX : 0.0f;
				insetRight = (col < 2 && scaledX) ? insetX : 0.0f;
				insetTop = (row > 0 && scaledY) ? insetY : 0.0f;
				insetBottom = (row < 2 && scaledY) ? insetY : 0.0f;
			}

			Vec2 texCoordMin((static_cast<float>(textureRect.left) + srcX[col] + insetLeft) / textureWidth,
					(static_cast<float>(textureRect.top) + srcY[row] + insetTop) / textureHeight);
			Vec2 texCoordMax(
					(static_cast<float>(textureRect.left) + srcX[col] + srcWidth[col] - insetRight)
							/ textureWidth,
					(static_cast<float>(textureRect.top) + srcY[row] + srcHeight[row] - insetBottom)
							/ textureHeight);

			target.drawQuad(cellTransform, cellSize, color, texture, states.shader, states.blendMode,
					texCoordMin, texCoordMax);
		}
	}
}

} /* namespace gl2d */
