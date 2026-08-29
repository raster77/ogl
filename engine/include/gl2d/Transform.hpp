#ifndef TRANSFORM_HPP_
#define TRANSFORM_HPP_

#include "gl2d/Math.hpp"

namespace gl2d {

/**
 * @brief A local-to-parent transform, built incrementally via translate/rotate/scale, in the style of
 * SFML's `sf::Transform`.
 *
 * Unlike `Transformable` -- which decorates a `Drawable` shape with position/rotation/scale/origin
 * state and derives a matrix from it -- `Transform` is a standalone builder for callers constructing
 * raw vertex data outside the shape hierarchy (a custom `PrimitiveArray`, a hand-built vertex buffer).
 * `translate`/`rotate`/`scale` each combine a new matrix onto the right of the current one, so calling
 * them in that order yields `translate * rotate * scale`, matching `Transformable::getTransform`'s
 * convention; `transformPoint` then applies the result to a local point the same way
 * `transformPoint2D` does for a raw `Mat4`.
 */
class Transform {
public:
	/**
	 * @brief Builds the identity transform.
	 */
	constexpr Transform() : matrix(Mat4::identity()) {
	}

	/**
	 * @brief Wraps an existing matrix, to keep combining transforms built elsewhere.
	 *
	 * @param existing Matrix to wrap.
	 */
	constexpr explicit Transform(const Mat4& existing) : matrix(existing) {
	}

	/**
	 * @brief Combines a translation into this transform.
	 *
	 * @param offset Translation vector.
	 * @return `*this`, for chaining.
	 */
	constexpr Transform& translate(const Vec2& offset) {
		matrix = matrix * Mat4::translate(Vec3(offset, 0.0f));
		return *this;
	}

	/**
	 * @brief Combines a rotation into this transform.
	 *
	 * @param angleDegrees Rotation angle, in degrees.
	 * @return `*this`, for chaining.
	 * @note Not `constexpr`, unlike the rest of this class: `Mat4::rotateZ` needs `std::cos`/`std::sin`.
	 */
	Transform& rotate(float angleDegrees);

	/**
	 * @brief Combines a scale into this transform.
	 *
	 * @param factor Per-axis scale factors.
	 * @return `*this`, for chaining.
	 */
	constexpr Transform& scale(const Vec2& factor) {
		matrix = matrix * Mat4::scale(Vec3(factor.x, factor.y, 1.0f));
		return *this;
	}

	/**
	 * @brief Combines another transform into this one.
	 *
	 * @param other Transform applied first.
	 * @return `*this`, for chaining.
	 */
	constexpr Transform& combine(const Transform& other) {
		matrix = matrix * other.matrix;
		return *this;
	}

	/**
	 * @brief Transforms a local point lying in the z = 0 plane.
	 *
	 * @param point Point in local coordinates.
	 * @return The point in the parent coordinate system.
	 */
	constexpr Vec2 transformPoint(const Vec2& point) const {
		const Vec3 result = transformPoint2D(matrix, point.x, point.y);
		return Vec2(result.x, result.y);
	}

	/**
	 * @brief Transforms a local point lying in the z = 0 plane.
	 *
	 * @param x Point's local x coordinate.
	 * @param y Point's local y coordinate.
	 * @return The point in the parent coordinate system.
	 */
	constexpr Vec2 transformPoint(float x, float y) const {
		return transformPoint(Vec2(x, y));
	}

	/**
	 * @brief Gets the underlying matrix, ready to hand to `RenderWindow::drawQuad`/`drawCircle`/`drawPrimitives`.
	 *
	 * @return The combined transform matrix.
	 */
	constexpr const Mat4& getMatrix() const {
		return matrix;
	}

private:
	Mat4 matrix;
};

} /* namespace gl2d */

#endif /* TRANSFORM_HPP_ */
