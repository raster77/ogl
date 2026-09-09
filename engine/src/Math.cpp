#include "gl2d/Math.hpp"

#include <cmath>

namespace gl2d {

/* Everything else lives in Math.hpp as constexpr: these types sit on the renderer's hot path (four
 * matrix-vector products per quad, one per circle point), where a non-inlinable call per operation
 * costs far more than the arithmetic itself. rotateZ stays here because std::cos/std::sin are not
 * constexpr, and the transform cache in Transformable means it now runs only when a shape moves. */
float distance(const Vec2& a, const Vec2& b) {
	Vec2 delta = b - a;
	return std::sqrt(delta.x * delta.x + delta.y * delta.y);
}

Mat4 Mat4::rotateZ(float angleRadians) {
	Mat4 result = Mat4::identity();

	float cosAngle = std::cos(angleRadians);
	float sinAngle = std::sin(angleRadians);

	result.elements[0] = cosAngle;
	result.elements[1] = sinAngle;
	result.elements[4] = -sinAngle;
	result.elements[5] = cosAngle;

	return result;
}

} /* namespace gl2d */
