#include "gl2d/ImageData.hpp"

#include <algorithm>

namespace gl2d {

ImageData::ImageData(int width, int height) :
		width(static_cast<uint32_t>(std::max(width, 0))),
		height(static_cast<uint32_t>(std::max(height, 0))) {
	data.assign(static_cast<std::size_t>(this->width) * this->height * 4, 0);
}

uint32_t ImageData::getWidth() const {
	return width;
}

uint32_t ImageData::getHeight() const {
	return height;
}

} /* namespace gl2d */
