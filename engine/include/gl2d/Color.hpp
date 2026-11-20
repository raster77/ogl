#ifndef COLOR_HPP_
#define COLOR_HPP_

#include "gl2d/ApiExport.hpp"

#include "gl2d/Math.hpp"

#include <cstdint>

namespace gl2d {

/**
 * @brief An RGBA color with 8-bit channels.
 */
class Color {
public:
	/**
	 * @brief Builds an opaque black color.
	 */
	constexpr Color() : r(0), g(0), b(0), a(255) {
	}

	/**
	 * @brief Builds a color from its four channels.
	 *
	 * @param r Red channel, 0-255.
	 * @param g Green channel, 0-255.
	 * @param b Blue channel, 0-255.
	 * @param a Alpha channel, 0-255, defaults to fully opaque.
	 */
	constexpr Color(uint8_t r, uint8_t g, uint8_t b, uint8_t a = 255) : r(r), g(g), b(b), a(a) {
	}

	/**
	 * @brief Converts this color to a normalized `vec4`, ready to hand to a shader.
	 *
	 * @return The color with each channel mapped from [0, 255] to [0, 1].
	 */
	/* GL2D_API sits on this one out-of-line member rather than on the class, on purpose: exporting
	 * the class would make the `inline constexpr Color Color::BLACK = ...` definitions below static
	 * data members of a dllimport class, which MSVC rejects (C2491) in every consumer. */
	GL2D_API Vec4 toVec4() const;

	/**
	 * @brief Tells whether all four channels match another color's.
	 *
	 * @param other Color to compare against.
	 * @return `true` if `r`, `g`, `b` and `a` are all equal.
	 */
	constexpr bool operator==(const Color& other) const = default;

	/** @brief Red channel, 0-255. */
	uint8_t r;

	/** @brief Green channel, 0-255. */
	uint8_t g;

	/** @brief Blue channel, 0-255. */
	uint8_t b;

	/** @brief Alpha channel, 0-255; 0 is fully transparent, 255 fully opaque. */
	uint8_t a;

	/** @brief Opaque black. */
	static const Color BLACK;

	/** @brief Opaque white. */
	static const Color WHITE;

	/** @brief Opaque red. */
	static const Color RED;

	/** @brief Opaque green. */
	static const Color GREEN;

	/** @brief Opaque blue. */
	static const Color BLUE;

	/** @brief Opaque yellow. */
	static const Color YELLOW;

	/** @brief Opaque magenta. */
	static const Color MAGENTA;

	/** @brief Opaque cyan. */
	static const Color CYAN;

	/** @brief Fully transparent; a tint that draws nothing. */
	static const Color NO_COLOR;
};

/* Constant-initialized, not dynamically initialized: the constructors above are constexpr, so these
 * hold their value before any dynamic initialization runs. A shape declared at namespace scope in
 * another translation unit therefore cannot be built from a WHITE that is still zeroed. */
inline constexpr Color Color::BLACK = Color(0, 0, 0);
inline constexpr Color Color::WHITE = Color(255, 255, 255);
inline constexpr Color Color::RED = Color(255, 0, 0);
inline constexpr Color Color::GREEN = Color(0, 255, 0);
inline constexpr Color Color::BLUE = Color(0, 0, 255);
inline constexpr Color Color::YELLOW = Color(255, 255, 0);
inline constexpr Color Color::MAGENTA = Color(255, 0, 255);
inline constexpr Color Color::CYAN = Color(0, 255, 255);
inline constexpr Color Color::NO_COLOR = Color(0, 0, 0, 0);

} /* namespace gl2d */

#endif /* COLOR_HPP_ */
