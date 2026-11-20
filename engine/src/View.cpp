#include "gl2d/View.hpp"

namespace gl2d {

View::View() : center(500.0f, 500.0f), size(1000.0f, 1000.0f), rotation(0.0f),
		viewportPosition(0.0f, 0.0f), viewportSize(1.0f, 1.0f), viewProjection(Mat4::identity()),
		viewProjectionDirty(true) {
}

View::View(const Vec2& center, const Vec2& size) : center(center), size(size), rotation(0.0f),
		viewportPosition(0.0f, 0.0f), viewportSize(1.0f, 1.0f), viewProjection(Mat4::identity()),
		viewProjectionDirty(true) {
}

void View::setCenter(const Vec2& newCenter) {
	center = newCenter;
	viewProjectionDirty = true;
}

const Vec2& View::getCenter() const {
	return center;
}

void View::setSize(const Vec2& newSize) {
	size = newSize;
	viewProjectionDirty = true;
}

const Vec2& View::getSize() const {
	return size;
}

void View::setRotation(float rotationDegrees) {
	rotation = rotationDegrees;
	viewProjectionDirty = true;
}

float View::getRotation() const {
	return rotation;
}

void View::setViewport(const Vec2& newPosition, const Vec2& newSize) {
	viewportPosition = newPosition;
	viewportSize = newSize;
}

const Vec2& View::getViewportPosition() const {
	return viewportPosition;
}

const Vec2& View::getViewportSize() const {
	return viewportSize;
}

const Mat4& View::getViewProjectionMatrix() const {
	if (!viewProjectionDirty) {
		return viewProjection;
	}
	viewProjectionDirty = false;

	/* An extent of zero on either axis would make the orthographic projection divide by zero and
	 * spread infinities (then NaNs) over every transformed vertex, silently blanking the whole
	 * window. Such a view maps nothing, so fall back to a well-defined identity instead. */
	if (size.x == 0.0f || size.y == 0.0f) {
		viewProjection = Mat4::identity();
		return viewProjection;
	}

	float halfWidth = size.x / 2.0f;
	float halfHeight = size.y / 2.0f;

	/* Centered on the origin, not on `center`: the view matrix below already translates world
	 * coordinates so that `center` lands on the origin. Bottom/top are swapped on purpose, to flip
	 * the Y axis so that, with no rotation, increasing world Y moves down the screen (a
	 * screen-like convention). */
	Mat4 projection = Mat4::ortho(-halfWidth, halfWidth, halfHeight, -halfHeight, -1.0f, 1.0f);

	Mat4 inverseRotation = Mat4::rotateZ(-toRadians(rotation));
	Mat4 inverseTranslation = Mat4::translate(Vec3(-center.x, -center.y, 0.0f));
	Mat4 view = inverseRotation * inverseTranslation;

	viewProjection = projection * view;
	return viewProjection;
}

Mat4 View::getInverseViewProjectionMatrix() const {
	if (size.x == 0.0f || size.y == 0.0f) {
		return Mat4::identity();
	}

	/* Derived rather than computed: the projection built above is purely diagonal -- the view's
	 * translation is a separate factor -- so inverting the whole product needs no general 4x4
	 * inversion, only the reversed product of three trivially invertible factors. The scale undoes
	 * the orthographic extents, including the deliberate Y flip. */
	Mat4 inverseProjection = Mat4::scale(Vec3(size.x / 2.0f, -size.y / 2.0f, -1.0f));
	Mat4 rotationMatrix = Mat4::rotateZ(toRadians(rotation));
	Mat4 translation = Mat4::translate(Vec3(center, 0.0f));

	return translation * rotationMatrix * inverseProjection;
}

} /* namespace gl2d */
