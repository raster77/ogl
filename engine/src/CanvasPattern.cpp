#include "gl2d/CanvasPattern.hpp"

namespace gl2d {

CanvasPattern::CanvasPattern(const std::shared_ptr<Texture2D>& texture, PatternRepetition repetition) :
		texture(texture), repetition(repetition) {
	if (!texture || !texture->isValid()) {
		return;
	}

	/* Deliberately no default label -- see Canvas.cpp's blendModeFor for the convention this
	 * follows, armed by -Werror=switch. */
	switch (repetition) {
	case PatternRepetition::Repeat:
		texture->setRepeat(true, true);
		break;
	case PatternRepetition::RepeatX:
		texture->setRepeat(true, false);
		break;
	case PatternRepetition::RepeatY:
		texture->setRepeat(false, true);
		break;
	case PatternRepetition::NoRepeat:
		texture->setRepeat(false, false);
		break;
	}
}

const std::shared_ptr<Texture2D>& CanvasPattern::getTexture() const {
	return texture;
}

PatternRepetition CanvasPattern::getRepetition() const {
	return repetition;
}

Vec2 CanvasPattern::texCoordAt(const Vec2& point) const {
	if (!texture || !texture->isValid()) {
		return Vec2();
	}

	float width = static_cast<float>(texture->getWidth());
	float height = static_cast<float>(texture->getHeight());
	return Vec2(width > 0.0f ? point.x / width : 0.0f, height > 0.0f ? point.y / height : 0.0f);
}

} /* namespace gl2d */
