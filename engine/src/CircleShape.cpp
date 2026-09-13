#include "gl2d/CircleShape.hpp"

#include "gl2d/RenderStates.hpp"
#include "gl2d/RenderWindow.hpp"

#include <algorithm>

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

	return FloatRect(boundsMin.x, boundsMin.y, boundsMax.x - boundsMin.x, boundsMax.y - boundsMin.y);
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

	if (outlineThickness != 0.0f) {
		/* A second, larger circle drawn behind the fill, sharing its center: drawCircle derives its
		 * local center from the radius it's given (radius, radius), so the local offset below shifts
		 * that derived center back by outlineThickness on each axis to line it up with the fill's. */
		Mat4 outlineTransform =
				transform * Mat4::translate(Vec3(-outlineThickness, -outlineThickness, 0.0f));
		target.drawCircle(outlineTransform, radius + outlineThickness, pointCount, outlineColor,
				states.shader, states.blendMode);
	}

	target.drawCircle(transform, radius, pointCount, color, states.shader, states.blendMode);
}

} /* namespace gl2d */
