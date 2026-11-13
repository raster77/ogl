#ifndef CONVEXSHAPE_HPP_
#define CONVEXSHAPE_HPP_

#include "gl2d/ApiExport.hpp"

#include "gl2d/Color.hpp"
#include "gl2d/Drawable.hpp"
#include "gl2d/Math.hpp"
#include "gl2d/Rect.hpp"
#include "gl2d/Transformable.hpp"
#include "gl2d/Vertex.hpp"

#include <cstddef>
#include <vector>

namespace gl2d {

/**
 * @brief A filled, solid-color convex polygon of caller-defined point count -- the general-purpose
 * shape `RectangleShape`/`CircleShape` don't cover (a triangle, a hexagon, or any other convex
 * polygon).
 *
 * Points are local coordinates, listed in order around the polygon's boundary (clockwise or
 * counter-clockwise, either is fine as long as it's consistent) -- typically all placed directly
 * around the local origin `(0, 0)` (e.g. `radius * (cos(angle), sin(angle))` for a regular
 * polygon), which then doubles as a natural pivot for `Transformable::setOrigin` to override. The
 * polygon must actually be convex: fewer than 3 points draws nothing, and a concave point order
 * draws whatever a triangle fan from point 0 happens to produce, which is usually not the shape a
 * caller intended.
 */
class GL2D_API ConvexShape : public Drawable, public Transformable {
public:
	/**
	 * @brief Builds a convex polygon with the given number of points, all at the local origin
	 * until set via `setPoint`.
	 *
	 * @param pointCount Number of points; can also be changed later with `setPointCount`.
	 */
	explicit ConvexShape(std::size_t pointCount = 0);

	/**
	 * @brief Sets the number of points.
	 *
	 * Growing appends points at the local origin; shrinking discards the excess -- the same
	 * resize semantics as `PrimitiveArray::resize`.
	 *
	 * @param count New point count.
	 */
	void setPointCount(std::size_t count);

	/**
	 * @brief Gets the number of points.
	 *
	 * @return The current point count.
	 */
	std::size_t getPointCount() const;

	/**
	 * @brief Sets one point's local position.
	 *
	 * @param index Point index; must be less than `getPointCount()`.
	 * @param point New local position.
	 */
	void setPoint(std::size_t index, const Vec2& point);

	/**
	 * @brief Gets one point's local position.
	 *
	 * @param index Point index; must be less than `getPointCount()`.
	 * @return The point's local position.
	 */
	const Vec2& getPoint(std::size_t index) const;

	/**
	 * @brief Gets the polygon's bounding box in world space, for hit-testing/collision.
	 *
	 * `Transformable::getGlobalTransform()` applied to the local box covering both the fill and the
	 * outline (whichever reaches furthest -- the same box `draw()` culls against). Fewer than 3
	 * points draws nothing, and returns an empty rect at the origin the same way.
	 *
	 * @return The polygon's world-space bounding box.
	 */
	FloatRect getGlobalBounds() const;

	/**
	 * @brief Sets the fill color.
	 *
	 * @param newColor New fill color.
	 */
	void setColor(const Color& newColor);

	/**
	 * @brief Gets the fill color.
	 *
	 * @return The current fill color.
	 */
	const Color& getColor() const;

	/**
	 * @brief Sets the outline color.
	 *
	 * Only visible once `setOutlineThickness` is given a non-zero value.
	 *
	 * @param newColor New outline color.
	 */
	void setOutlineColor(const Color& newColor);

	/**
	 * @brief Gets the outline color.
	 *
	 * @return The current outline color.
	 */
	const Color& getOutlineColor() const;

	/**
	 * @brief Sets the outline thickness.
	 *
	 * Unlike `RectangleShape`/`CircleShape` -- which grow a scaled duplicate of their own simple
	 * geometry -- an arbitrary polygon's outline is a ring built by offsetting each point outward
	 * along its mitred corner normal, so it keeps a uniform thickness around corners of any angle;
	 * see `ConvexShape.cpp`. A negative thickness grows the outline inward instead. Zero (the
	 * default) draws no outline at all.
	 *
	 * @param newThickness New outline thickness.
	 */
	void setOutlineThickness(float newThickness);

	/**
	 * @brief Gets the outline thickness.
	 *
	 * @return The current outline thickness.
	 */
	float getOutlineThickness() const;

protected:
	/**
	 * @brief Submits this polygon's fill, then its outline (if set), to the render window.
	 *
	 * @param target Render window this shape is being drawn into.
	 * @param states Extra per-draw state (e.g. a custom shader) to draw with.
	 */
	void draw(RenderWindow& target, const RenderStates& states) const override;

private:
	/**
	 * @brief Rebuilds `cachedFillVertices`/`cachedOutlineVertices` and their bounds if a setter
	 * invalidated them.
	 *
	 * These vertices depend only on `points`/`color`/`outlineColor`/`outlineThickness`, never on this
	 * shape's transform, so a shape that isn't being reshaped every frame recomputes nothing here --
	 * the same reasoning as `Transformable::cachedTransform`.
	 */
	void updateVerticesIfDirty() const;

	std::vector<Vec2> points;
	Color color;
	Color outlineColor;
	float outlineThickness;

	/* Mutable so draw() stays const: this cache is an implementation detail, not observable state. */
	mutable std::vector<Vertex> cachedFillVertices;
	mutable std::vector<Vertex> cachedOutlineVertices;

	/* Local-space box around both vertex sets above, so draw() can ask RenderWindow::isVisible
	 * whether this shape is worth submitting at all. Cached with the vertices rather than measured
	 * per draw because it costs nothing here: it is rebuilt only when the points actually change,
	 * whereas RenderWindow::drawPrimitives can only find the same box after transforming every
	 * vertex. One box covers both passes -- whichever of outline and fill reaches furthest. */
	mutable Vec2 cachedBoundsMin;
	mutable Vec2 cachedBoundsMax;

	mutable bool verticesDirty = true;
};

} /* namespace gl2d */

#endif /* CONVEXSHAPE_HPP_ */
