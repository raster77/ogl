#ifndef TRANSFORMABLE_HPP_
#define TRANSFORMABLE_HPP_

#include "gl2d/Math.hpp"

namespace gl2d {

/**
 * @brief Decorates a drawable with position/rotation/scale/origin state, in the style of SFML's
 * `sf::Transformable`.
 *
 * Meant to be inherited by drawable shapes (`RectangleShape`, `Sprite`, `CircleShape`, ...) alongside
 * `Drawable`.
 */
class Transformable {
public:
	/**
	 * @brief Builds an identity transform: position (0, 0), no rotation, scale (1, 1), origin (0, 0).
	 */
	Transformable();

	/* No virtual destructor: this mixin declares no other virtual function, and shapes are always
	 * owned and destroyed through Drawable (which does have one) or as concrete objects. Adding one
	 * here would only put a second vtable pointer in every shape. */
	~Transformable() = default;

	/**
	 * @brief Sets the object's position.
	 *
	 * @param newPosition New position, in the parent coordinate system.
	 */
	void setPosition(const Vec2& newPosition);

	/**
	 * @brief Offsets the object's current position.
	 *
	 * @param offset Vector added to the current position.
	 */
	void move(const Vec2& offset);

	/**
	 * @brief Gets the object's position.
	 *
	 * @return The current position.
	 */
	const Vec2& getPosition() const;

	/**
	 * @brief Sets the object's rotation.
	 *
	 * @param rotationDegrees New rotation, in degrees.
	 */
	void setRotation(float rotationDegrees);

	/**
	 * @brief Offsets the object's current rotation.
	 *
	 * @param angleDegrees Angle added to the current rotation, in degrees.
	 */
	void rotate(float angleDegrees);

	/**
	 * @brief Gets the object's rotation.
	 *
	 * @return The current rotation, in degrees.
	 */
	float getRotation() const;

	/**
	 * @brief Sets the object's scale factors.
	 *
	 * @param newScale New per-axis scale factors.
	 */
	void setScale(const Vec2& newScale);

	/**
	 * @brief Multiplies the object's current scale factors.
	 *
	 * @param factor Per-axis factor applied to the current scale.
	 */
	void scale(const Vec2& factor);

	/**
	 * @brief Gets the object's scale factors.
	 *
	 * @return The current per-axis scale factors.
	 */
	const Vec2& getScale() const;

	/**
	 * @brief Sets the local origin, the pivot point used for position, rotation and scale.
	 *
	 * @param newOrigin New origin, in the object's local coordinate system.
	 */
	void setOrigin(const Vec2& newOrigin);

	/**
	 * @brief Gets the local origin.
	 *
	 * @return The current origin, in the object's local coordinate system.
	 */
	const Vec2& getOrigin() const;

	/**
	 * @brief Builds the combined local-to-parent transform matrix.
	 *
	 * Cached: the matrix is rebuilt only after a setter changed one of the components, so redrawing a
	 * shape that has not moved costs nothing. The reference stays valid until the next such change.
	 *
	 * @return A matrix equivalent to translate(position) * rotate(rotation) * scale(scale) * translate(-origin).
	 */
	const Mat4& getTransform() const;

private:
	Vec2 position;
	float rotation;
	Vec2 scaleFactors;
	Vec2 origin;

	/* Mutable so that getTransform stays const: the cache is an implementation detail, not part of
	 * the object's observable state. */
	mutable Mat4 cachedTransform;
	mutable bool transformDirty;
};

} /* namespace gl2d */

#endif /* TRANSFORMABLE_HPP_ */
