#ifndef CIRCLESHAPE_HPP_
#define CIRCLESHAPE_HPP_

#include "gl2d/ApiExport.hpp"

#include "gl2d/Color.hpp"
#include "gl2d/Drawable.hpp"
#include "gl2d/Rect.hpp"
#include "gl2d/Transformable.hpp"
#include "gl2d/Vertex.hpp"

#include <cstdint>
#include <vector>

namespace gl2d {

/**
 * @brief A filled, solid-color circle approximated by a triangle fan.
 *
 * Its local bounding box spans from `(0, 0)` to `(2 * getRadius(), 2 * getRadius())`, with the
 * circle centered at `(getRadius(), getRadius())`; combine with `Transformable::setOrigin` to
 * rotate or scale around a different pivot (e.g. its center).
 */
class GL2D_API CircleShape : public Drawable, public Transformable {
public:
	/**
	 * @brief Builds a circle, filled white.
	 *
	 * @param radius Circle radius.
	 * @param pointCount Number of points approximating the circle's outline, clamped to
	 * `RenderWindow::MAX_CIRCLE_POINTS`.
	 */
	explicit CircleShape(float radius = 0.0f, uint32_t pointCount = 32);

	/**
	 * @brief Sets the circle's radius.
	 *
	 * @param newRadius New radius.
	 */
	void setRadius(float newRadius);

	/**
	 * @brief Gets the circle's radius.
	 *
	 * @return The current radius.
	 */
	float getRadius() const;

	/**
	 * @brief Gets the circle's bounding box in world space, for hit-testing/collision.
	 *
	 * `Transformable::getGlobalTransform()` applied to the local `(0, 0)`-`(2 * getRadius(), 2 * getRadius())`
	 * bounding box documented above, widened by the outline thickness on every side when it is
	 * positive (a negative thickness grows inward and leaves the box unchanged). Conservative under rotation around an off-center origin: see `transformAabb` in `Math.hpp`.
	 *
	 * @return The circle's world-space bounding box.
	 */
	FloatRect getGlobalBounds() const;

	/**
	 * @brief Sets the number of points approximating the circle's outline.
	 *
	 * Higher values give a smoother circle, up to `RenderWindow::MAX_CIRCLE_POINTS`, which is the
	 * largest count the renderer's circle buffer holds; anything above it is clamped, so
	 * `getPointCount` always reports what is actually drawn. Fewer than 3 points can't form a
	 * triangle fan and the circle is skipped at draw time.
	 *
	 * @param newPointCount New point count, clamped to `RenderWindow::MAX_CIRCLE_POINTS`.
	 */
	void setPointCount(uint32_t newPointCount);

	/**
	 * @brief Gets the number of points approximating the circle's outline.
	 *
	 * @return The current point count, never above `RenderWindow::MAX_CIRCLE_POINTS`.
	 */
	uint32_t getPointCount() const;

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
	 * The outline grows outward from the circle's rim by this amount, in local units, leaving the
	 * fill's radius unchanged. A negative thickness grows the outline inward instead. Zero (the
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
	 * @brief Submits this circle's triangle fan, then its outline ring (if set), to the render window.
	 *
	 * @param target Render window this shape is being drawn into.
	 * @param states Extra per-draw state (e.g. a custom shader) to draw with.
	 */
	void draw(RenderWindow& target, const RenderStates& states) const override;

private:
	float radius;
	uint32_t pointCount;
	Color color;
	Color outlineColor;
	float outlineThickness;

	/* Outline ring built by draw(), kept between calls only to reuse its capacity. */
	mutable std::vector<Vertex> outlineVertices;
};

} /* namespace gl2d */

#endif /* CIRCLESHAPE_HPP_ */
