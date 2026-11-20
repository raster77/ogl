#ifndef OCCLUDER_HPP_
#define OCCLUDER_HPP_

#include "gl2d/ApiExport.hpp"

#include "gl2d/Math.hpp"
#include "gl2d/Transformable.hpp"

#include <cstddef>
#include <vector>

namespace gl2d {

/**
 * @brief A closed polygon that blocks light: what a `LightLayer` casts shadows from.
 *
 * Pure data, like `Light`: an `Occluder` draws nothing. Its points are local, transformed by the
 * `Transformable` state like a shape's geometry -- and since `Transformable::setParent` works here
 * too, an occluder parented to the shape it stands for (with the same local points) follows it with
 * no other wiring.
 *
 * Any simple polygon works, convex or not, in either winding: the layer works the orientation out
 * itself. Fewer than three points blocks nothing.
 *
 * A light standing *inside* an occluder ignores it (a lantern in a crate lights its surroundings),
 * since from there its edges face every way at once and any shadow would be meaningless.
 *
 * By default only the region *behind* the polygon is shadowed and its own body stays lit, which
 * suits an object seen at an angle, whose lit side is what the scene draws. `setBlocksBody` makes the
 * body dark too, for a wall seen from above.
 *
 * Not thread-safe, even for reads: `getTriangles` is `const` but fills a mutable cache, so two
 * threads reading the same occluder at once are a data race.
 */
class GL2D_API Occluder : public Transformable {
public:
	/**
	 * @brief Builds an occluder with `pointCount` points, all at the local origin.
	 *
	 * @param pointCount Number of points; can be changed later with `setPointCount`.
	 */
	explicit Occluder(std::size_t pointCount = 0);

	/**
	 * @brief Resizes the polygon; new points sit at the local origin.
	 *
	 * @param count New number of points.
	 */
	void setPointCount(std::size_t count);

	/**
	 * @brief Gets the number of points.
	 *
	 * @return The point count.
	 */
	std::size_t getPointCount() const;

	/**
	 * @brief Sets one point, in local coordinates.
	 *
	 * @param index Point to set; ignored if out of range.
	 * @param point New local position.
	 */
	void setPoint(std::size_t index, const Vec2& point);

	/**
	 * @brief Gets one point, in local coordinates.
	 *
	 * @param index Point to read.
	 * @return The local position, or `(0, 0)` if out of range.
	 */
	Vec2 getPoint(std::size_t index) const;

	/**
	 * @brief Turns the polygon into the rectangle `(0, 0)` to `size`, anchored like `RectangleShape`.
	 *
	 * @param size Width and height of the rectangle.
	 */
	void setAsRectangle(const Vec2& size);

	/**
	 * @brief Turns the polygon into a regular polygon centered on `center`.
	 *
	 * With enough points this stands for a circle, as `CircleShape` does for drawing.
	 *
	 * @param center Center, in local coordinates.
	 * @param radius Distance from the center to each corner.
	 * @param pointCount Number of corners; clamped to at least 3.
	 */
	void setAsRegularPolygon(const Vec2& center, float radius, std::size_t pointCount);

	/**
	 * @brief Sets whether the polygon's own area is dark under a light, besides the shadow behind it.
	 *
	 * @param newBlocksBody `true` to darken the body; `false` (the default) to leave it lit.
	 */
	void setBlocksBody(bool newBlocksBody);

	/**
	 * @brief Tells whether the polygon's own area is dark under a light.
	 *
	 * @return `true` if it is.
	 */
	bool getBlocksBody() const;

	/**
	 * @brief Gets a triangulation of the polygon, as indices into its points.
	 *
	 * Ear clipping, so it works for a concave polygon too. Built on first use and again after the
	 * points change; a transform never invalidates it, affine maps keep a triangulation valid.
	 *
	 * @return Three indices per triangle; empty for fewer than three points.
	 */
	const std::vector<std::size_t>& getTriangles() const;

	/**
	 * @brief Gets the polygon in world coordinates.
	 *
	 * Goes through `getGlobalTransform`, so a parent's transform is included.
	 *
	 * @return Every point, transformed.
	 */
	std::vector<Vec2> getGlobalPoints() const;

private:
	std::vector<Vec2> points;
	bool blocksBody;

	/* Cached by getTriangles(); const because it is a pure function of `points`. */
	mutable std::vector<std::size_t> triangles;
	mutable bool trianglesValid;
};

} /* namespace gl2d */

#endif /* OCCLUDER_HPP_ */
