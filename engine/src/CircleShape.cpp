#include "gl2d/CircleShape.hpp"

#include "gl2d/PrimitiveArray.hpp"
#include "gl2d/RenderStates.hpp"
#include "gl2d/RenderWindow.hpp"

#include <algorithm>
#include <cmath>

namespace gl2d {

CircleShape::CircleShape(float radius, uint32_t pointCount) :
		radius(radius), pointCount(std::min(pointCount, RenderWindow::MAX_CIRCLE_POINTS)),
		color(Color::WHITE), outlineColor(Color::WHITE), outlineThickness(0.0f) {
}

void CircleShape::setRadius(float newRadius) {
	radius = newRadius;
}

float CircleShape::getRadius() const {
	return radius;
}

FloatRect CircleShape::getGlobalBounds() const {
	/* The outline grows outlineThickness past every side, the same offset draw() applies; a negative
	 * thickness grows inward and stays inside the fill, so only a positive one widens the box. */
	float grow = outlineThickness > 0.0f ? outlineThickness : 0.0f;

	Vec2 boundsMin, boundsMax;
	transformAabb(getGlobalTransform(), Vec2(-grow, -grow),
			Vec2(radius * 2.0f + grow, radius * 2.0f + grow), boundsMin, boundsMax);

	return FloatRect::fromMinMax(boundsMin, boundsMax);
}

void CircleShape::setPointCount(uint32_t newPointCount) {
	/* Clamped here rather than only at draw time, so that getPointCount reports what is actually
	 * drawn instead of a value the renderer silently truncates. */
	pointCount = std::min(newPointCount, RenderWindow::MAX_CIRCLE_POINTS);
}

uint32_t CircleShape::getPointCount() const {
	return pointCount;
}

void CircleShape::setColor(const Color& newColor) {
	color = newColor;
}

const Color& CircleShape::getColor() const {
	return color;
}

void CircleShape::setOutlineColor(const Color& newColor) {
	outlineColor = newColor;
}

const Color& CircleShape::getOutlineColor() const {
	return outlineColor;
}

void CircleShape::setOutlineThickness(float newThickness) {
	outlineThickness = newThickness;
}

float CircleShape::getOutlineThickness() const {
	return outlineThickness;
}

void CircleShape::draw(RenderWindow& target, const RenderStates& states) const {
	Mat4 transform = getGlobalTransform();

	target.drawCircle(transform, radius, pointCount, color, states.shader, states.blendMode);

	if (outlineThickness == 0.0f || pointCount < 3) {
		return;
	}

	/* The outline is a ring drawn over the fill, as in SFML -- never a larger disc behind it: an
	 * inward (negative) outline would then be entirely covered by the fill, and a translucent fill
	 * would show the outline color across its whole interior. The ring runs from the fill's rim out
	 * to radius + thickness, or in to radius - |thickness| (clamped at the center). Its rim points
	 * use the same angles as drawCircle's fan, so both edges line up exactly. */
	float outerRadius = radius + std::max(outlineThickness, 0.0f);
	float innerRadius = std::max(radius - std::max(-outlineThickness, 0.0f), 0.0f);
	Vec2 center(radius, radius);

	outlineVertices.clear();
	outlineVertices.reserve(2 * (static_cast<std::size_t>(pointCount) + 1));
	for (uint32_t i = 0; i <= pointCount; ++i) {
		float angle = (static_cast<float>(i % pointCount) / static_cast<float>(pointCount)) * 2.0f * PI;
		Vec2 direction(std::cos(angle), std::sin(angle));
		outlineVertices.emplace_back(center + direction * innerRadius, outlineColor);
		outlineVertices.emplace_back(center + direction * outerRadius, outlineColor);
	}

	target.drawPrimitives(transform, outlineVertices.data(), outlineVertices.size(),
			PrimitiveType::TriangleStrip, states.shader, states.blendMode);
}

} /* namespace gl2d */
