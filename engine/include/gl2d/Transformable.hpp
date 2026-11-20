#ifndef TRANSFORMABLE_HPP_
#define TRANSFORMABLE_HPP_

#include "gl2d/ApiExport.hpp"

#include "gl2d/Math.hpp"

namespace gl2d {

/**
 * @brief Decorates a drawable with position/rotation/scale/origin state.
 *
 * Meant to be inherited by drawable shapes (`RectangleShape`, `Sprite`, `CircleShape`, ...) alongside
 * `Drawable`.
 */
class GL2D_API Transformable {
public:
	/**
	 * @brief Builds an identity transform: position (0, 0), no rotation, scale (1, 1), origin (0, 0).
	 */
	Transformable();

	/* No virtual destructor: this mixin declares no other virtual function, and shapes are always
	 * owned and destroyed through Drawable (which does have one) or as concrete objects. Adding one
	 * here would only put a second vtable pointer in every shape. The destructor stays public because
	 * a bare `Transformable` is a legitimate parent node (`setParent`); never `delete` a derived
	 * object (`Light`, `Occluder`) through a `Transformable*`. */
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

	/**
	 * @brief Sets this object's parent, whose transform is prepended to this object's own when
	 * `getGlobalTransform` composes them.
	 *
	 * Non-owning, in keeping with `gl2d` having no scene graph: the caller still owns both objects and
	 * their render loop, this only records which one's transform the other builds on. The parent must
	 * be neither destroyed nor *moved* while this object points to it, or be cleared with
	 * `setParent(nullptr)` first -- nothing here checks for a dangling pointer. Moving is the easy one
	 * to miss: a `std::vector<RectangleShape>` that reallocates on `push_back` moves every element,
	 * leaving each child's `parent` pointing at freed memory. Keep parents in a container that never
	 * relocates its elements (`std::deque` grown only at its ends, `std::list`, a
	 * `std::vector<std::unique_ptr<...>>`), or reserve the vector's final size before taking any
	 * pointer. Passing `nullptr` (the default) detaches from any current parent.
	 *
	 * A parent that would create a cycle -- this object itself, or any object that already has this
	 * one among its ancestors -- is refused: the call logs to `std::cerr` and leaves the current parent
	 * unchanged, since `getGlobalTransform` would otherwise recurse until the stack overflows.
	 *
	 * @param newParent New parent, or `nullptr` for none.
	 */
	void setParent(const Transformable* newParent);

	/**
	 * @brief Gets this object's parent.
	 *
	 * @return The current parent, or `nullptr` if none.
	 */
	const Transformable* getParent() const;

	/**
	 * @brief Builds the combined local-to-world transform matrix, composing this object's own
	 * transform with every ancestor's, root first.
	 *
	 * Unlike `getTransform`, this is not cached: a parent's transform can change without this object
	 * knowing, so it walks the parent chain on every call instead. Equivalent to `getTransform()` when
	 * there is no parent. Shapes draw and report `getGlobalBounds()` through this rather than
	 * `getTransform()`, so setting a parent affects both without further wiring.
	 *
	 * @return A matrix equivalent to `(parent ? parent->getGlobalTransform() : identity) * getTransform()`.
	 */
	Mat4 getGlobalTransform() const;

private:
	Vec2 position;
	float rotation;
	Vec2 scaleFactors;
	Vec2 origin;
	const Transformable* parent;

	/* Mutable so that getTransform stays const: the cache is an implementation detail, not part of
	 * the object's observable state. */
	mutable Mat4 cachedTransform;
	mutable bool transformDirty;
};

} /* namespace gl2d */

#endif /* TRANSFORMABLE_HPP_ */
