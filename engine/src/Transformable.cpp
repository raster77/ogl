#include "gl2d/Transformable.hpp"

#include <iostream>

namespace gl2d {

Transformable::Transformable() :
		position(0.0f, 0.0f), rotation(0.0f), scaleFactors(1.0f, 1.0f), origin(0.0f, 0.0f),
		parent(nullptr), transformDirty(true) {
}

void Transformable::setPosition(const Vec2& newPosition) {
	position = newPosition;
	transformDirty = true;
}

void Transformable::move(const Vec2& offset) {
	position = position + offset;
	transformDirty = true;
}

const Vec2& Transformable::getPosition() const {
	return position;
}

void Transformable::setRotation(float rotationDegrees) {
	rotation = rotationDegrees;
	transformDirty = true;
}

void Transformable::rotate(float angleDegrees) {
	rotation += angleDegrees;
	transformDirty = true;
}

float Transformable::getRotation() const {
	return rotation;
}

void Transformable::setScale(const Vec2& newScale) {
	scaleFactors = newScale;
	transformDirty = true;
}

void Transformable::scale(const Vec2& factor) {
	scaleFactors = Vec2(scaleFactors.x * factor.x, scaleFactors.y * factor.y);
	transformDirty = true;
}

const Vec2& Transformable::getScale() const {
	return scaleFactors;
}

void Transformable::setOrigin(const Vec2& newOrigin) {
	origin = newOrigin;
	transformDirty = true;
}

const Vec2& Transformable::getOrigin() const {
	return origin;
}

const Mat4& Transformable::getTransform() const {
	if (transformDirty) {
		Mat4 translation = Mat4::translate(Vec3(position, 0.0f));
		Mat4 rotationMatrix = Mat4::rotateZ(toRadians(rotation));
		Mat4 scaleMatrix = Mat4::scale(Vec3(scaleFactors.x, scaleFactors.y, 1.0f));
		Mat4 originTranslation = Mat4::translate(Vec3(-origin.x, -origin.y, 0.0f));

		cachedTransform = translation * rotationMatrix * scaleMatrix * originTranslation;
		transformDirty = false;
	}

	return cachedTransform;
}

void Transformable::setParent(const Transformable* newParent) {
	/* getGlobalTransform recurses up the chain, so a cycle would overflow the stack on the next draw
	 * or getGlobalBounds. Walking up from newParent is cheap for the shallow chains this is meant for. */
	for (const Transformable* ancestor = newParent; ancestor != nullptr; ancestor = ancestor->parent) {
		if (ancestor == this) {
			std::cerr << "gl2d::Transformable::setParent: refusing a parent that would create a cycle"
					<< std::endl;
			return;
		}
	}

	parent = newParent;
}

const Transformable* Transformable::getParent() const {
	return parent;
}

Mat4 Transformable::getGlobalTransform() const {
	/* multiplyAffine2D rather than operator*: every matrix in the chain is built by getTransform, so
	 * the product only moves six values -- twelve multiplications per ancestor instead of sixty-four. */
	return parent ? parent->getGlobalTransform().multiplyAffine2D(getTransform()) : getTransform();
}

} /* namespace gl2d */
