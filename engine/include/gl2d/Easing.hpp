#ifndef EASING_HPP_
#define EASING_HPP_

#include "gl2d/ApiExport.hpp"

namespace gl2d {

/**
 * @brief Named interpolation curves for `Tween`, from the standard "easing" catalog popularized by
 * Robert Penner.
 *
 * Every curve *currently listed* maps the closed interval [0, 1] to itself (0 to 0, 1 to 1); the
 * difference between them is only the shape of that mapping in between -- `QuadIn` starts slow and
 * accelerates, `QuadOut` starts fast and decelerates, `QuadInOut` does both either side of the
 * midpoint, and likewise for the steeper `Cubic` family and the gentler `Sine` family.
 *
 * That the range stays inside [0, 1] is a property of these ten curves, not of the catalog: the
 * `Back`, `Elastic` and `Bounce` families deliberately overshoot past 0 or 1 before settling. Adding
 * one is fine, but note that it splits `Tween`'s behaviour by value type -- `Tween<float>` and the
 * `Tween<Vec2>` family let the overshoot through (which is the point of those curves), while
 * `Tween<Color>` flattens it against the clamp in `lerp(const Color&, const Color&, float)`, since a
 * channel outside [0, 255] cannot survive the trip back through `uint8_t`.
 */
enum class Easing {
	/** @brief Constant speed: `t` maps to itself. */
	Linear,

	/** @brief Quadratic ease-in: starts slow, accelerates into the end. */
	QuadIn,

	/** @brief Quadratic ease-out: starts fast, decelerates into the end. */
	QuadOut,

	/** @brief Quadratic ease-in-out: accelerates into the midpoint, decelerates out of it. */
	QuadInOut,

	/** @brief Cubic ease-in: a steeper `QuadIn`. */
	CubicIn,

	/** @brief Cubic ease-out: a steeper `QuadOut`. */
	CubicOut,

	/** @brief Cubic ease-in-out: a steeper `QuadInOut`. */
	CubicInOut,

	/** @brief Sinusoidal ease-in: the gentlest of the three ease-in curves. */
	SineIn,

	/** @brief Sinusoidal ease-out: the gentlest of the three ease-out curves. */
	SineOut,

	/** @brief Sinusoidal ease-in-out: the gentlest of the three ease-in-out curves. */
	SineInOut,
};

/**
 * @brief Remaps a linear progress ratio through a named easing curve.
 *
 * @param easing Curve to apply.
 * @param t Linear progress ratio, expected in [0, 1]. Every curve maps 0 to 0 and 1 to 1, and every
 * curve listed today is monotone, so a caller passing an already-clamped `t` gets back a value in
 * [0, 1] too -- an overshooting curve added later (`Back`/`Elastic`/`Bounce`) would not preserve that.
 * @return The eased progress ratio.
 */
GL2D_API float applyEasing(Easing easing, float t);

} /* namespace gl2d */

#endif /* EASING_HPP_ */
