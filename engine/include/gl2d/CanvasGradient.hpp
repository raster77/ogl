#ifndef CANVASGRADIENT_HPP_
#define CANVASGRADIENT_HPP_

#include "gl2d/ApiExport.hpp"

#include "gl2d/Color.hpp"
#include "gl2d/Math.hpp"

#include <vector>

namespace gl2d {

/**
 * @brief A color ramp usable as `Canvas`'s fill/stroke style, in the style of the real Canvas 2D
 * API's `CanvasGradient` -- built by `Canvas::createLinearGradient`/`Canvas::createRadialGradient`
 * and filled in with `addColorStop`.
 *
 * Unlike the real API, `Canvas` does not evaluate a gradient per pixel: it samples `sample()` at
 * each vertex of a finely subdivided mesh (see the note on gradients in `Canvas`'s class
 * documentation) and lets the GPU interpolate between them, the same polyline-approximation trade
 * `arc`/`quadraticCurveTo` make for curves -- a stop boundary crossing the interior of one mesh
 * triangle blends smoothly across it rather than showing a sharp edge, and an unusually small mesh
 * (or an unusually large shape) can show faint faceting. A gradient's coordinates are read in
 * whatever local coordinate system is active when it is drawn *with* -- matching `Canvas`'s
 * existing convention for `fillRect`/`fill` et al., all local-space and transformed once by the
 * draw call -- not the one active when the gradient was created.
 */
class GL2D_API CanvasGradient {
public:
	/**
	 * @brief Builds a linear gradient between two points.
	 *
	 * @param x0 Start point's X coordinate.
	 * @param y0 Start point's Y coordinate.
	 * @param x1 End point's X coordinate.
	 * @param y1 End point's Y coordinate.
	 */
	CanvasGradient(float x0, float y0, float x1, float y1);

	/**
	 * @brief Builds a radial gradient between two circles, in the style of the real API's
	 * two-circle `createRadialGradient` -- the common case of a single circle growing outward from
	 * a point is `r0 = 0`.
	 *
	 * @param x0 Start circle center's X coordinate.
	 * @param y0 Start circle center's Y coordinate.
	 * @param r0 Start circle radius; negative values are clamped to 0.
	 * @param x1 End circle center's X coordinate.
	 * @param y1 End circle center's Y coordinate.
	 * @param r1 End circle radius; negative values are clamped to 0.
	 */
	CanvasGradient(float x0, float y0, float r0, float x1, float y1, float r1);

	/**
	 * @brief Adds a color stop.
	 *
	 * Stops are kept sorted by offset regardless of call order, matching the real API accepting
	 * them in any order.
	 *
	 * @param offset Position along the gradient, clamped to [0, 1].
	 * @param color Color at that position.
	 */
	void addColorStop(float offset, const Color& color);

	/**
	 * @brief Whether the gradient can produce a pixel that is not fully opaque.
	 *
	 * @return `true` if any stop has alpha below 255, if there are no stops (transparent black), or
	 * if the gradient is radial (a point covered by neither circle is transparent).
	 */
	bool canBeTranslucent() const;

	/**
	 * @brief Samples the gradient's color at a point, in the coordinate system its endpoints were
	 * given in.
	 *
	 * With no stops, returns transparent black; a point beyond the first/last stop clamps to that
	 * stop's color instead of extrapolating, matching the real API's default ("pad") extend
	 * behavior. For a radial gradient, a point covered by neither circle (only reachable when the
	 * two circles' radii shrink towards each other away from the point) also returns transparent.
	 *
	 * @param point Point to sample, local space.
	 * @return The interpolated color at that point.
	 */
	Color sample(const Vec2& point) const;

private:
	/**
	 * @brief One offset/color pair of the ramp, kept sorted by `offset` in `stops`.
	 */
	struct Stop {
		float offset;
		Color color;
	};

	/**
	 * @brief Gets the interpolated color at a parametric position along the gradient's ramp.
	 *
	 * @param t Parametric position; clamped to [0, 1] before use.
	 * @return The color at that position, from `stops`.
	 */
	Color colorAt(float t) const;

	bool radial = false;
	Vec2 start;
	Vec2 end;
	float startRadius = 0.0f;
	float endRadius = 0.0f;
	std::vector<Stop> stops;
};

} /* namespace gl2d */

#endif /* CANVASGRADIENT_HPP_ */
