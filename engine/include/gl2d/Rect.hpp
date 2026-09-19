#ifndef RECT_HPP_
#define RECT_HPP_

#include "gl2d/Math.hpp"

#include <cstdint>

namespace gl2d {

/**
 * @brief An axis-aligned pixel rectangle.
 *
 * Addresses a sub-region of a `Texture2D` in texel space -- e.g. `Sprite::setTextureRect` -- rather
 * than the normalized [0, 1] coordinates `RenderWindow::drawQuad` takes directly. Also used for
 * `RenderWindow::setScissor`, in framebuffer pixel space instead of texel space.
 */
class IntRect {
public:
	/**
	 * @brief Builds an empty rect at the origin.
	 */
	constexpr IntRect() : left(0), top(0), width(0), height(0) {
	}

	/**
	 * @brief Builds a rect from its position and size.
	 *
	 * @param left Left edge, in texels.
	 * @param top Top edge, in texels.
	 * @param width Width, in texels; negative flips horizontally when the rect is sampled.
	 * @param height Height, in texels; negative flips vertically when the rect is sampled.
	 */
	constexpr IntRect(int32_t left, int32_t top, int32_t width, int32_t height) :
			left(left), top(top), width(width), height(height) {
	}

	/** @brief Left edge, in texels. */
	int32_t left;

	/** @brief Top edge, in texels. */
	int32_t top;

	/** @brief Width, in texels; negative flips horizontally when the rect is sampled. */
	int32_t width;

	/** @brief Height, in texels; negative flips vertically when the rect is sampled. */
	int32_t height;

	/** @brief Compares two rects component-wise. */
	constexpr bool operator==(const IntRect&) const = default;
};

/**
 * @brief An axis-aligned floating-point rectangle.
 *
 * The world-space hit-test/collision primitive for the engine's shapes -- see
 * `RectangleShape::getGlobalBounds`, `Sprite::getGlobalBounds`, `CircleShape::getGlobalBounds`,
 * `ConvexShape::getGlobalBounds`, `NinePatchSprite::getGlobalBounds`, `Text::getGlobalBounds` and
 * `SdfText::getGlobalBounds` -- and the local layout box `Text`/`SdfText::getLocalBounds` return.
 * An axis-aligned box is conservative for a rotated shape (its empty corners are "inside"); for an
 * exact test, bring the point into the shape's local space with `Transform::getInverse` first.
 * Unlike `IntRect`, a
 * negative width/height carries no "flip" meaning here: `contains`/`intersects` normalize each
 * rect's edges internally, so which corner `left`/`top` names never affects the result.
 */
class FloatRect {
public:
	/**
	 * @brief Builds an empty rect at the origin.
	 */
	constexpr FloatRect() : left(0.0f), top(0.0f), width(0.0f), height(0.0f) {
	}

	/**
	 * @brief Builds a rect from its position and size.
	 *
	 * @param left Left edge.
	 * @param top Top edge.
	 * @param width Width; may be negative, see the class documentation.
	 * @param height Height; may be negative, see the class documentation.
	 */
	constexpr FloatRect(float left, float top, float width, float height) :
			left(left), top(top), width(width), height(height) {
	}

	/**
	 * @brief Builds a rect from two opposite corners.
	 *
	 * @param min Top-left corner.
	 * @param max Bottom-right corner.
	 * @return The rect spanning `min` to `max`.
	 */
	static constexpr FloatRect fromMinMax(const Vec2& min, const Vec2& max) {
		return FloatRect(min.x, min.y, max.x - min.x, max.y - min.y);
	}

	/** @brief Left edge. */
	float left;

	/** @brief Top edge. */
	float top;

	/** @brief Width; may be negative, see the class documentation. */
	float width;

	/** @brief Height; may be negative, see the class documentation. */
	float height;

	/**
	 * @brief Gets the rect's position.
	 *
	 * @return `(left, top)`.
	 */
	constexpr Vec2 getPosition() const {
		return Vec2(left, top);
	}

	/**
	 * @brief Gets the rect's size.
	 *
	 * @return `(width, height)`.
	 */
	constexpr Vec2 getSize() const {
		return Vec2(width, height);
	}

	/**
	 * @brief Tells whether a point lies within this rectangle.
	 *
	 * The lower edges are inclusive and the upper edges exclusive, so two rectangles sharing an
	 * edge never both claim a point exactly on it.
	 *
	 * @param point Point to test.
	 * @return `true` if the point lies within this rectangle.
	 */
	constexpr bool contains(const Vec2& point) const {
		float minX = (left < left + width) ? left : left + width;
		float maxX = (left < left + width) ? left + width : left;
		float minY = (top < top + height) ? top : top + height;
		float maxY = (top < top + height) ? top + height : top;

		return point.x >= minX && point.x < maxX && point.y >= minY && point.y < maxY;
	}

	/**
	 * @brief Tells whether this rectangle overlaps another.
	 *
	 * @param other Rectangle to test against.
	 * @return `true` if the two rectangles' areas overlap.
	 */
	constexpr bool intersects(const FloatRect& other) const {
		float minX = (left < left + width) ? left : left + width;
		float maxX = (left < left + width) ? left + width : left;
		float minY = (top < top + height) ? top : top + height;
		float maxY = (top < top + height) ? top + height : top;
		float otherMinX = (other.left < other.left + other.width) ? other.left : other.left + other.width;
		float otherMaxX = (other.left < other.left + other.width) ? other.left + other.width : other.left;
		float otherMinY = (other.top < other.top + other.height) ? other.top : other.top + other.height;
		float otherMaxY = (other.top < other.top + other.height) ? other.top + other.height : other.top;

		return minX < otherMaxX && maxX > otherMinX && minY < otherMaxY && maxY > otherMinY;
	}

	/** @brief Compares two rects component-wise. */
	constexpr bool operator==(const FloatRect&) const = default;
};

} /* namespace gl2d */

#endif /* RECT_HPP_ */
