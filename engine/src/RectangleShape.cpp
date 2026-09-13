#include "gl2d/RectangleShape.hpp"

#include "gl2d/RenderStates.hpp"
#include "gl2d/RenderWindow.hpp"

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

	return FloatRect(boundsMin.x, boundsMin.y, boundsMax.x - boundsMin.x, boundsMax.y - boundsMin.y);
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

	if (outlineThickness != 0.0f) {
		/* The outline is a second, larger quad drawn behind the fill: its local corners sit
		 * outlineThickness further out on every side, offset before the shared transform applies so
		 * the offset itself gets scaled/rotated along with the rest of the shape. */
		Mat4 outlineTransform =
				transform * Mat4::translate(Vec3(-outlineThickness, -outlineThickness, 0.0f));
		Vec2 outlineSize = size + Vec2(outlineThickness, outlineThickness) * 2.0f;
		target.drawQuad(outlineTransform, outlineSize, outlineColor, nullptr, states.shader,
				states.blendMode);
	}

	target.drawQuad(transform, size, color, nullptr, states.shader, states.blendMode);
}

} /* namespace gl2d */
