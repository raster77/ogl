#ifndef PRIMITIVEARRAY_HPP_
#define PRIMITIVEARRAY_HPP_

#include "gl2d/Drawable.hpp"
#include "gl2d/Transformable.hpp"
#include "gl2d/Vertex.hpp"

#include <cstddef>
#include <vector>

namespace gl2d {

/**
 * @brief How consecutive vertices of a `PrimitiveArray` assemble into shapes, in the style of
 * SFML's `sf::PrimitiveType`.
 */
enum class PrimitiveType {
	Points, Lines, LineStrip, Triangles, TriangleStrip, TriangleFan
};

/**
 * @brief A raw, per-vertex-colored set of points/lines/triangles, in the style of SFML's
 * `sf::VertexArray` -- for debug drawing or geometry `RectangleShape`, `Sprite` and `CircleShape`
 * don't cover.
 *
 * Vertices are given directly rather than derived from a size or radius; `Transformable`'s
 * position/rotation/scale/origin still apply on top, transforming every vertex the same way a
 * shape's local corners are transformed.
 */
class PrimitiveArray : public Drawable, public Transformable {
public:
	/**
	 * @brief Builds an empty primitive array.
	 *
	 * @param type How vertices are assembled into shapes.
	 */
	explicit PrimitiveArray(PrimitiveType type = PrimitiveType::Points);

	/**
	 * @brief Sets how vertices are assembled into shapes.
	 *
	 * @param newType New primitive type.
	 */
	void setPrimitiveType(PrimitiveType newType);

	/**
	 * @brief Gets how vertices are assembled into shapes.
	 *
	 * @return The current primitive type.
	 */
	PrimitiveType getPrimitiveType() const;

	/**
	 * @brief Gets the number of vertices.
	 *
	 * @return The current vertex count.
	 */
	std::size_t getVertexCount() const;

	/**
	 * @brief Resizes the vertex array.
	 *
	 * Growing appends default-constructed (local origin, white) vertices; shrinking discards the
	 * excess.
	 *
	 * @param count New vertex count.
	 */
	void resize(std::size_t count);

	/**
	 * @brief Appends a vertex.
	 *
	 * @param vertex Vertex to add.
	 */
	void append(const Vertex& vertex);

	/**
	 * @brief Removes every vertex; the primitive type is left unchanged.
	 */
	void clear();

	/**
	 * @brief Accesses a vertex for reading or writing.
	 *
	 * @param index Vertex index; must be less than `getVertexCount()`.
	 * @return Reference to the vertex.
	 */
	Vertex& operator[](std::size_t index);

	/**
	 * @brief Accesses a vertex for reading.
	 *
	 * @param index Vertex index; must be less than `getVertexCount()`.
	 * @return Const reference to the vertex.
	 */
	const Vertex& operator[](std::size_t index) const;

protected:
	/**
	 * @brief Submits this array's vertices to the render window.
	 *
	 * @param target Render window this object is being drawn into.
	 * @param states Extra per-draw state (e.g. a custom shader) to draw with.
	 */
	void draw(RenderWindow& target, const RenderStates& states) const override;

private:
	PrimitiveType type;
	std::vector<Vertex> vertices;
};

} /* namespace gl2d */

#endif /* PRIMITIVEARRAY_HPP_ */
