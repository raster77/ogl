#ifndef RECT_HPP_
#define RECT_HPP_

#include <cstdint>

namespace gl2d {

/**
 * @brief An axis-aligned pixel rectangle, in the style of SFML's `sf::IntRect`.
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

} /* namespace gl2d */

#endif /* RECT_HPP_ */
