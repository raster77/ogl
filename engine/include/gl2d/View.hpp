#ifndef VIEW_HPP_
#define VIEW_HPP_

#include "gl2d/ApiExport.hpp"

#include "gl2d/Math.hpp"

namespace gl2d {

/**
 * @brief A 2D camera defined by a center, a size and a rotation.
 *
 * Uses a screen-like coordinate system: for a view with no rotation, `getCenter() - getSize() / 2`
 * is the top-left corner and Y grows downward.
 */
class GL2D_API View {
public:
	/**
	 * @brief Builds a default view: a 1000x1000 area whose top-left corner is (0, 0), no rotation.
	 *
	 * Unlike a zero-sized one, it is directly usable.
	 */
	View();

	/**
	 * @brief Builds a view from a center and a size.
	 *
	 * @param center World position mapped to the center of the target.
	 * @param size Visible width and height, in world units.
	 */
	View(const Vec2& center, const Vec2& size);

	/**
	 * @brief Sets the world position mapped to the center of the target.
	 *
	 * @param newCenter New center.
	 */
	void setCenter(const Vec2& newCenter);

	/**
	 * @brief Gets the world position mapped to the center of the target.
	 *
	 * @return The current center.
	 */
	const Vec2& getCenter() const;

	/**
	 * @brief Sets the visible width and height.
	 *
	 * A size with a zero component maps no area at all: such a view is treated as the identity
	 * transform rather than producing a degenerate projection.
	 *
	 * @param newSize New size, in world units.
	 */
	void setSize(const Vec2& newSize);

	/**
	 * @brief Gets the visible width and height.
	 *
	 * @return The current size, in world units.
	 */
	const Vec2& getSize() const;

	/**
	 * @brief Sets the view's rotation.
	 *
	 * @param rotationDegrees New rotation, in degrees.
	 */
	void setRotation(float rotationDegrees);

	/**
	 * @brief Gets the view's rotation.
	 *
	 * @return The current rotation, in degrees.
	 */
	float getRotation() const;

	/**
	 * @brief Sets the normalized sub-rectangle of the target this view renders into.
	 *
	 * Lets a view fill only part of the target instead of all of it -- how split-screen and a
	 * minimap are built: draw the main scene with a full viewport, then a second view with a
	 * smaller one (e.g. position `(0.7, 0.0)`, size `(0.3, 0.3)`) layered over a corner. Coordinates
	 * are normalized to `[0, 1]` regardless of the target's actual pixel size, so the same view
	 * definition works whether the target is a window or a `RenderTexture` of any dimensions.
	 * Expressed as two `Vec2`s rather than a float rect -- this engine's only rect type, `IntRect`,
	 * is integer and texel-space (`Sprite::setTextureRect`), not a fit for a normalized float rect;
	 * the same reasoning `RenderWindow::drawQuad`'s `texCoordMin`/`texCoordMax` follows for a
	 * texture sub-rectangle.
	 *
	 * @param newPosition Normalized top-left corner of the viewport; `(0, 0)` by default.
	 * @param newSize Normalized width and height of the viewport; `(1, 1)` by default.
	 */
	void setViewport(const Vec2& newPosition, const Vec2& newSize);

	/**
	 * @brief Gets the normalized top-left corner of this view's viewport.
	 *
	 * @return The current viewport position.
	 */
	const Vec2& getViewportPosition() const;

	/**
	 * @brief Gets the normalized width and height of this view's viewport.
	 *
	 * @return The current viewport size.
	 */
	const Vec2& getViewportSize() const;

	/**
	 * @brief Builds the combined view-projection matrix for this view.
	 *
	 * Cached behind a dirty flag set by the center, size and rotation setters, so the cos/sin and
	 * the two 4x4 products run once per change rather than once per flush.
	 *
	 * @return The matrix mapping world coordinates to clip space, or the identity matrix if the
	 * view's size has a zero component. The reference stays valid until the view changes or dies.
	 */
	const Mat4& getViewProjectionMatrix() const;

	/**
	 * @brief Builds the inverse of `getViewProjectionMatrix`, mapping clip space back to world space.
	 *
	 * Used by `RenderWindow::mapPixelToCoords` to turn a pixel position into world coordinates.
	 *
	 * @return The matrix mapping clip coordinates to world coordinates, or the identity matrix if the
	 * view's size has a zero component.
	 */
	Mat4 getInverseViewProjectionMatrix() const;

private:
	Vec2 center;
	Vec2 size;
	float rotation;
	Vec2 viewportPosition;
	Vec2 viewportSize;

	/* Cache of getViewProjectionMatrix; the viewport does not enter it. */
	mutable Mat4 viewProjection;
	mutable bool viewProjectionDirty;
};

} /* namespace gl2d */

#endif /* VIEW_HPP_ */
