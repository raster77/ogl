#include "gl2d/Color.hpp"

namespace gl2d {

Vec4 Color::toVec4() const {
	return Vec4(r / 255.0f, g / 255.0f, b / 255.0f, a / 255.0f);
}

} /* namespace gl2d */
