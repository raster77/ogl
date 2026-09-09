#ifndef VERTEX_HPP_
#define VERTEX_HPP_

#include "gl2d/Color.hpp"
#include "gl2d/Math.hpp"

namespace gl2d {

/**
 * @brief One point of a `PrimitiveArray`: a local position and a color, in the style of SFML's
 * `sf::Vertex`.
 */
struct Vertex {
	/**
	 * @brief Builds a vertex at the local origin, filled white.
	 */
	constexpr Vertex() = default;

	/**
	 * @brief Builds a vertex from a position and a color.
	 *
	 * @param position Local position; transformed by the owning `PrimitiveArray`'s `Transformable`
	 * state before drawing, the same way a shape's local geometry is.
	 * @param color Vertex color, defaults to white.
	 */
	constexpr explicit Vertex(const Vec2& position, const Color& color = Color::WHITE) :
			position(position), color(color) {
	}

	/** @brief Local position. */
	Vec2 position;

	/** @brief Vertex color. */
	Color color = Color::WHITE;

	/** @brief Texture coordinate, `(0, 0)` by default. Only meaningful when `RenderWindow::
	 * drawPrimitives` is given a texture -- ignored (and left unsampled, same as a default-
	 * constructed vertex) otherwise, matching `PrimitiveArray`'s existing per-vertex-colored,
	 * untextured usage. `Canvas` is the one caller that sets this, for `CanvasPattern`-filled
	 * geometry. */
	Vec2 texCoord;
};

} /* namespace gl2d */

#endif /* VERTEX_HPP_ */
