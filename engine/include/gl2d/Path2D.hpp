#ifndef PATH2D_HPP_
#define PATH2D_HPP_

#include "gl2d/ApiExport.hpp"

#include "gl2d/Math.hpp"

#include <cstddef>
#include <vector>

namespace gl2d {

/**
 * @brief A standalone, reusable 2D path, in the style of the real API's `Path2D` -- built once with
 * the same `moveTo`/`lineTo`/`arc`/`ellipse`/`rect`/`roundRect`/`quadraticCurveTo`/`bezierCurveTo`/
 * `closePath` vocabulary `Canvas`'s own current path uses, then drawn (or hit-tested) any number of
 * times, on any number of `Canvas`es, via `Canvas::fill(const Path2D&, FillRule)`,
 * `Canvas::stroke(const Path2D&)`, `Canvas::clip(const Path2D&, FillRule)`,
 * `Canvas::isPointInPath(const Path2D&, float, float, FillRule)` and
 * `Canvas::isPointInStroke(const Path2D&, float, float)` -- unlike `Canvas`'s own path, which lives
 * only inside that one `Canvas` and is cleared by its next `beginPath()`.
 *
 * Holds only geometry: unlike `Canvas`, a `Path2D` has no transform, style or fill/stroke color of
 * its own -- every one of those `Canvas` methods reads it through *that* `Canvas`'s current
 * transform and current style at the time of the call, the same way `Canvas::fill()`/`stroke()`/
 * `clip()` already read `Canvas`'s own path through its current transform. A `Path2D` built once
 * and drawn on two `Canvas`es (or twice on the same one, at two different transforms) is therefore
 * placed/styled independently each time -- only its shape is shared.
 *
 * Copyable and movable like any value type (no owned GPU or window resource): copy-constructing one
 * from another is this class's equivalent of the real API's `new Path2D(otherPath)`.
 *
 * Not thread-safe, even for reads: `getPointAt`/`getTangentAt` are `const` but rebuild a mutable
 * arc-length table the first time they run after a change, so two threads calling them on the same
 * path race on it. Give each thread its own copy, or call one of them once (single-threaded) after
 * the last mutation so the table is already built.
 *
 * A smaller surface than the real API's `Path2D`: no constructor from an SVG path-data string, and
 * no `addPath` (appending one path's subpaths into another). Curves/arcs are eagerly flattened into
 * polylines as they are added (see `Canvas`'s class documentation's note on the same choice for its
 * own path) rather than kept as retained commands, so a `Path2D` cannot be losslessly serialized
 * back out as SVG-style path data either.
 */
class GL2D_API Path2D {
public:
	/**
	 * @brief One subpath: a run of local-space points started by `moveTo`/`rect` or (if the path
	 * was empty) `arc`/`lineTo`, and extended by further `lineTo`/`arc` calls.
	 *
	 * Public (unlike `Canvas`'s identically-shaped private `Subpath`) so `Canvas`'s `Path2D`-taking
	 * overloads can read `getSubpaths()` directly -- see `Canvas::fillSubpaths`/`strokeSubpaths`/
	 * `clipSubpaths` and the point-in-path/point-in-stroke helpers, which are written once against
	 * this shape and consume either `Canvas`'s own path or an external `Path2D`'s the same way.
	 */
	struct Subpath {
		/** @brief This subpath's points, in local space, in order. */
		std::vector<Vec2> points;

		/** @brief Whether `closePath()`/`rect()`/`roundRect()` sealed this subpath. */
		bool closed = false;
	};

	/**
	 * @brief Builds an empty path.
	 */
	Path2D() = default;

	/**
	 * @brief Clears every subpath, leaving an empty path -- the same reset `Canvas::beginPath()`
	 * performs on a `Canvas`'s own current path.
	 */
	void beginPath();

	/**
	 * @brief Starts a new subpath at a point, with no segment connecting it to whatever came
	 * before.
	 *
	 * @param x Point's X coordinate.
	 * @param y Point's Y coordinate.
	 */
	void moveTo(float x, float y);

	/**
	 * @brief Appends a straight segment from the current subpath's last point to a new point, or
	 * (if the path is empty) starts one at that point instead, matching the real API's behavior for
	 * a `lineTo` with no current point.
	 *
	 * @param x New point's X coordinate.
	 * @param y New point's Y coordinate.
	 */
	void lineTo(float x, float y);

	/**
	 * @brief Appends a circular arc, sampled into straight segments, in the style of the real API's
	 * `arc`.
	 *
	 * @param x Circle center's X coordinate.
	 * @param y Circle center's Y coordinate.
	 * @param radius Circle radius.
	 * @param startAngle Starting angle, in radians, measured from the positive X axis.
	 * @param endAngle Ending angle, in radians.
	 * @param counterclockwise `true` to sweep the decreasing-angle way; `false` (the default)
	 * sweeps increasing.
	 */
	void arc(float x, float y, float radius, float startAngle, float endAngle,
			bool counterclockwise = false);

	/**
	 * @brief Appends an elliptical arc, sampled into straight segments, in the style of the real
	 * API's `ellipse`.
	 *
	 * @param x Ellipse center's X coordinate.
	 * @param y Ellipse center's Y coordinate.
	 * @param radiusX Ellipse radius along its own (unrotated) X axis.
	 * @param radiusY Ellipse radius along its own (unrotated) Y axis.
	 * @param rotation Ellipse's rotation, in radians, applied around its center.
	 * @param startAngle Starting angle, in radians, measured from the ellipse's own (rotated)
	 * positive X axis.
	 * @param endAngle Ending angle, in radians.
	 * @param counterclockwise `true` to sweep the decreasing-angle way; `false` (the default)
	 * sweeps increasing.
	 */
	void ellipse(float x, float y, float radiusX, float radiusY, float rotation, float startAngle,
			float endAngle, bool counterclockwise = false);

	/**
	 * @brief Appends a quadratic Bezier curve, sampled into straight segments, from the current
	 * subpath's last point.
	 *
	 * @param controlX Control point's X coordinate.
	 * @param controlY Control point's Y coordinate.
	 * @param x End point's X coordinate.
	 * @param y End point's Y coordinate.
	 */
	void quadraticCurveTo(float controlX, float controlY, float x, float y);

	/**
	 * @brief Appends a cubic Bezier curve, sampled into straight segments, from the current
	 * subpath's last point.
	 *
	 * @param control1X First control point's X coordinate.
	 * @param control1Y First control point's Y coordinate.
	 * @param control2X Second control point's X coordinate.
	 * @param control2Y Second control point's Y coordinate.
	 * @param x End point's X coordinate.
	 * @param y End point's Y coordinate.
	 */
	void bezierCurveTo(float control1X, float control1Y, float control2X, float control2Y, float x,
			float y);

	/**
	 * @brief Starts a new closed subpath outlining an axis-aligned rectangle, leaving whatever
	 * subpaths came before it in the path.
	 *
	 * @param x Left edge.
	 * @param y Top edge.
	 * @param width Rectangle width.
	 * @param height Rectangle height.
	 */
	void rect(float x, float y, float width, float height);

	/**
	 * @brief Starts a new closed subpath outlining an axis-aligned rectangle with uniformly rounded
	 * corners, leaving whatever subpaths came before it in the path -- see `Canvas::roundRect` for
	 * the same one-radius-for-all-four-corners limitation.
	 *
	 * @param x Left edge.
	 * @param y Top edge.
	 * @param width Rectangle width.
	 * @param height Rectangle height.
	 * @param radius Corner radius, clamped to `[0, min(width, height) / 2]`.
	 */
	void roundRect(float x, float y, float width, float height, float radius);

	/**
	 * @brief Marks the current subpath as closed and starts a new subpath at its first point, in
	 * the style of `Canvas::closePath` -- see its documentation for why the second half matters as
	 * much as the first.
	 *
	 * A no-op on an empty path.
	 */
	void closePath();

	/**
	 * @brief Gets every subpath making up this path, in order.
	 *
	 * @return The path's subpaths; empty for a freshly constructed or `beginPath()`'d path.
	 */
	const std::vector<Subpath>& getSubpaths() const;

	/**
	 * @brief Gets a point along one subpath, parameterized by arc length rather than by point index
	 * -- so a constant `t` step moves a constant distance along the subpath, regardless of how
	 * unevenly `bezierCurveTo`/`arc`/`lineTo` spaced out its flattened points. Meant for animating a
	 * `Transformable` along a path built once (e.g. `shape.setPosition(path.getPointAt(0, t))`,
	 * `t` itself driven by a `Tween<float>` from 0 to 1).
	 *
	 * A closed subpath (`Subpath::closed`) includes the implicit segment back to its first point in
	 * the arc-length calculation, matching what `Canvas::stroke` actually draws for it, even though
	 * that segment isn't a distinct entry in `Subpath::points`.
	 *
	 * Mind that `closePath()`/`rect()`/`roundRect()` each open a fresh subpath at the point the
	 * closed one started from (`startSubpathAfterClose`, the same rule `Canvas`'s own path follows):
	 * a path holding a single `rect()` has *two* subpaths, the second one a lone point that samples
	 * to itself at every `t`. The shape to animate along is the one before it, not
	 * `getSubpaths().size() - 1`.
	 *
	 * @param subpathIndex Which subpath to sample; must be less than `getSubpaths().size()`.
	 * @param t Position along the subpath, clamped to `[0, 1]` (a NaN reads as `0`) -- `0` is the
	 * subpath's first point, `1` its last (or, if closed, back at its first).
	 * @return The interpolated point, in local space; the subpath's only point if it holds just one,
	 * or the zero vector if it holds none.
	 */
	Vec2 getPointAt(std::size_t subpathIndex, float t) const;

	/**
	 * @brief Gets the unit tangent direction along one subpath at a given arc-length position, in
	 * the style of `getPointAt`.
	 *
	 * A segment whose two points coincide -- which `moveTo` onto an `arc`'s own start point, or a
	 * `roundRect` whose corner arcs meet with no straight edge between them, both produce -- has no
	 * direction of its own, so the direction comes from the neighbouring segment that does carry
	 * length, the same way `Canvas`'s stroking skips degenerate segments to keep every joint's
	 * neighbours well defined. At a joint between two ordinary segments the direction is the one
	 * *leaving* the joint, `t` increasing being the direction asked about.
	 *
	 * @param subpathIndex Which subpath to sample; must be less than `getSubpaths().size()`.
	 * @param t Position along the subpath, clamped to `[0, 1]` (a NaN reads as `0`).
	 * @return The unit tangent vector pointing in the direction of increasing `t`; the zero vector
	 * if the subpath holds fewer than 2 points, or if every one of its points coincides.
	 */
	Vec2 getTangentAt(std::size_t subpathIndex, float t) const;

private:
	/**
	 * @brief Opens a new subpath at the point the just-closed subpath started from -- see
	 * `Canvas::startSubpathAfterClose`, which this mirrors exactly.
	 */
	void startSubpathAfterClose();

	/**
	 * @brief Rebuilds `cumulativeLengths` if a mutator has invalidated it since the last call, so
	 * that `getPointAt`/`getTangentAt` only walk the points of a path that actually changed.
	 */
	void ensureCumulativeLengths() const;

	std::vector<Subpath> subpaths;

	/* Arc-length lookup table for getPointAt/getTangentAt, one entry per subpath (empty for a
	 * subpath of fewer than 2 points, which neither samples), rebuilt lazily on the first sample
	 * after a change rather than on every call: a path is typically built once and then sampled
	 * every frame, once per animated object. Mutable for the same reason Transformable's transform
	 * cache is -- the cache is an implementation detail, not part of the path's observable state.
	 * Every mutator above sets the dirty flag; a new one must do the same. */
	mutable std::vector<std::vector<float>> cumulativeLengths;
	mutable bool cumulativeLengthsDirty = true;
};

/**
 * @brief Samples an elliptical arc into a point list, following the real Canvas API's `ellipse`
 * sweep rules -- `arc`'s circular case is just this with `radiusX == radiusY` and no rotation.
 *
 * Shared by `Path2D::arc`/`ellipse`/`roundRect` and `Canvas::arc`/`ellipse`/`roundRect`, which
 * build identical geometry from identical arguments.
 *
 * @param x Ellipse center's X coordinate.
 * @param y Ellipse center's Y coordinate.
 * @param radiusX Ellipse radius along its own (unrotated) X axis.
 * @param radiusY Ellipse radius along its own (unrotated) Y axis.
 * @param rotation Ellipse's rotation, in radians, applied to every sampled point around the center.
 * @param startAngle Starting angle, in radians, measured from the ellipse's own (rotated) positive
 * X axis.
 * @param endAngle Ending angle, in radians.
 * @param counterclockwise `true` to sweep the decreasing-angle way.
 * @return Points along the arc, from `startAngle` to `endAngle` inclusive.
 */
GL2D_API std::vector<Vec2> buildEllipseArcPoints(float x, float y, float radiusX, float radiusY,
		float rotation, float startAngle, float endAngle, bool counterclockwise);

/**
 * @brief Samples a quadratic Bezier curve into a point list, excluding its start point (the
 * caller's existing last point).
 *
 * @param p0 Start point.
 * @param p1 Control point.
 * @param p2 End point.
 * @return Points from just after `p0` to `p2` inclusive.
 */
GL2D_API std::vector<Vec2> buildQuadraticBezierPoints(const Vec2& p0, const Vec2& p1, const Vec2& p2);

/**
 * @brief Samples a cubic Bezier curve into a point list, excluding its start point (the caller's
 * existing last point).
 *
 * @param p0 Start point.
 * @param p1 First control point.
 * @param p2 Second control point.
 * @param p3 End point.
 * @return Points from just after `p0` to `p3` inclusive.
 */
GL2D_API std::vector<Vec2> buildCubicBezierPoints(const Vec2& p0, const Vec2& p1, const Vec2& p2,
		const Vec2& p3);

} /* namespace gl2d */

#endif /* PATH2D_HPP_ */
