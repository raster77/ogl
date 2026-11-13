#include "gl2d/RectangleShape.hpp"

#include "gl2d/RenderStates.hpp"
#include "gl2d/RenderWindow.hpp"

#include <algorithm>

namespace gl2d {

RectangleShape::RectangleShape(const Vec2& size) :
		size(size), color(Color::WHITE), outlineColor(Color::WHITE), outlineThickness(0.0f) {
}

void RectangleShape::setSize(const Vec2& newSize) {
	size = newSize;
}

const Vec2& RectangleShape::getSize() const {
	return size;
}

FloatRect RectangleShape::getGlobalBounds() const {
	/* The outline grows outlineThickness past every side, the same offset draw() applies; a negative
	 * thickness grows inward and stays inside the fill, so only a positive one widens the box. */
	float grow = outlineThickness > 0.0f ? outlineThickness : 0.0f;

	Vec2 boundsMin, boundsMax;
	transformAabb(getGlobalTransform(), Vec2(-grow, -grow), size + Vec2(grow, grow), boundsMin, boundsMax);

	return FloatRect::fromMinMax(boundsMin, boundsMax);
}

void RectangleShape::setColor(const Color& newColor) {
	color = newColor;
}

const Color& RectangleShape::getColor() const {
	return color;
}

void RectangleShape::setOutlineColor(const Color& newColor) {
	outlineColor = newColor;
}

const Color& RectangleShape::getOutlineColor() const {
	return outlineColor;
}

void RectangleShape::setOutlineThickness(float newThickness) {
	outlineThickness = newThickness;
}

float RectangleShape::getOutlineThickness() const {
	return outlineThickness;
}

void RectangleShape::draw(RenderWindow& target, const RenderStates& states) const {
	Mat4 transform = getGlobalTransform();

	target.drawQuad(transform, size, color, nullptr, states.shader, states.blendMode);

	if (outlineThickness == 0.0f) {
		return;
	}

	/* The outline is a frame of four quads drawn over the fill, as in SFML -- never a full quad
	 * behind it: an inward (negative) outline would then be entirely covered by the fill, and a
	 * translucent fill would show the outline color across its whole interior. The frame spans
	 * outer box minus inner box: outer = fill grown by a positive thickness, inner = fill shrunk by
	 * a negative one, collapsed to the center when the thickness exceeds half the fill. Each quad is
	 * offset in local space before the shared transform, so it is scaled/rotated with the shape. */
	float outward = std::max(outlineThickness, 0.0f);
	float inward = std::max(-outlineThickness, 0.0f);

	Vec2 outerMin(-outward, -outward);
	Vec2 outerMax = size + Vec2(outward, outward);
	Vec2 innerMin(std::min(inward, size.x * 0.5f), std::min(inward, size.y * 0.5f));
	Vec2 innerMax(std::max(size.x - inward, innerMin.x), std::max(size.y - inward, innerMin.y));

	const Vec2 framePositions[4] = {
		outerMin,                        // Top, full outer width.
		Vec2(outerMin.x, innerMax.y),    // Bottom, full outer width.
		Vec2(outerMin.x, innerMin.y),    // Left, between top and bottom.
		Vec2(innerMax.x, innerMin.y),    // Right, between top and bottom.
	};
	const Vec2 frameSizes[4] = {
		Vec2(outerMax.x - outerMin.x, innerMin.y - outerMin.y),
		Vec2(outerMax.x - outerMin.x, outerMax.y - innerMax.y),
		Vec2(innerMin.x - outerMin.x, innerMax.y - innerMin.y),
		Vec2(outerMax.x - innerMax.x, innerMax.y - innerMin.y),
	};

	for (int i = 0; i < 4; ++i) {
		if (frameSizes[i].x > 0.0f && frameSizes[i].y > 0.0f) {
			target.drawQuad(Mat4::translatedBy(transform, framePositions[i]), frameSizes[i], outlineColor,
					nullptr, states.shader, states.blendMode);
		}
	}
}

} /* namespace gl2d */
