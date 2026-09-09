#ifndef VEC2MATH_HPP_
#define VEC2MATH_HPP_

#include "gl2d/Math.hpp"

#include <cmath>

namespace walkers {

/**
 * @brief Dot product of two vectors.
 *
 * @param a First vector.
 * @param b Second vector.
 * @return The dot product.
 */
inline float dot(const gl2d::Vec2& a, const gl2d::Vec2& b) {
	return a.x * b.x + a.y * b.y;
}

/**
 * @brief Squared length of a vector, avoiding the square root when only a comparison is needed.
 *
 * @param v Vector to measure.
 * @return The squared length.
 */
inline float lengthSquared(const gl2d::Vec2& v) {
	return dot(v, v);
}

/**
 * @brief Length of a vector.
 *
 * @param v Vector to measure.
 * @return The length.
 */
inline float length(const gl2d::Vec2& v) {
	return std::sqrt(lengthSquared(v));
}

/**
 * @brief Distance between two points.
 *
 * @param a First point.
 * @param b Second point.
 * @return The distance between them.
 */
inline float distance(const gl2d::Vec2& a, const gl2d::Vec2& b) {
	return length(b - a);
}

/**
 * @brief Normalizes a vector to unit length.
 *
 * @param v Vector to normalize.
 * @return The normalized vector, or the zero vector if `v` is too short to normalize safely.
 */
inline gl2d::Vec2 normalize(const gl2d::Vec2& v) {
	float len = length(v);
	if (len < 1e-6f) {
		return gl2d::Vec2(0.0f, 0.0f);
	}
	return v * (1.0f / len);
}

/**
 * @brief Linear interpolation between two floats.
 *
 * @param a Value at `t = 0`.
 * @param b Value at `t = 1`.
 * @param t Interpolation factor.
 * @return The interpolated value.
 */
inline float lerp(float a, float b, float t) {
	return a + (b - a) * t;
}

} /* namespace walkers */

#endif /* VEC2MATH_HPP_ */
