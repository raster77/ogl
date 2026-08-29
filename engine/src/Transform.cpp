#include "gl2d/Transform.hpp"

namespace gl2d {

Transform& Transform::rotate(float angleDegrees) {
	matrix = matrix * Mat4::rotateZ(toRadians(angleDegrees));
	return *this;
}

} /* namespace gl2d */
