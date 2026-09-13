#ifndef RECTANGLESHAPE_HPP_
#define RECTANGLESHAPE_HPP_

#include "gl2d/Color.hpp"
#include "gl2d/Drawable.hpp"
#include "gl2d/Math.hpp"
#include "gl2d/Rect.hpp"
#include "gl2d/Transformable.hpp"

namespace gl2d {

/**
 * @brief A filled, solid-color rectangle, in the style of SFML's `sf::RectangleShape`.
 *
 * Its local bounding box spans from `(0, 0)` to `getSize()`; combine with `Transformable::setOrigin`
 * to rotate or scale around a different pivot (e.g. its center).
 */
class RectangleShape : public Drawable, public Transformable {
public:
	/**
	 * @brief Builds a rectangle of the given size, filled white.
	 *
	 * @param size Width and height of the rectangle.
	 */
	explicit RectangleShape(const Vec2& size = Vec2());

	/**
	 * @brief Sets the rectangle's size.
	 *
	 * @param newSize New width and height.
	 */
	void setSize(const Vec2& newSize);

	/**
	 * @brief Gets the rectangle's size.
	 *
	 * @return The current width and height.
	 */
	const Vec2& getSize() const;

	/**
	 * @brief Gets the rectangle's bounding box in world space, for hit-testing/collision.
	 *
	 * `Transformable::getGlobalTransform()` applied to the local `(0, 0)`-`getSize()` bounding box
	 * documented above, widened by the outline thickness on every side when it is positive (a
	 * negative thickness grows inward and leaves the box unchanged).
	 *
	 * @return The rectangle's world-space bounding box.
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
	 * The outline grows outward from the rectangle's edges by this amount, in local units, leaving
	 * the fill's bounds unchanged -- matching `sf::Shape`. A negative thickness grows the outline
	 * inward instead. Zero (the default) draws no outline at all.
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
	 * @brief Submits this rectangle's quad to the render window.
	 *
	 * @param target Render window this shape is being drawn into.
	 * @param states Extra per-draw state (e.g. a custom shader) to draw with.
	 */
	void draw(RenderWindow& target, const RenderStates& states) const override;

private:
	Vec2 size;
	Color color;
	Color outlineColor;
	float outlineThickness;
};

} /* namespace gl2d */

#endif /* RECTANGLESHAPE_HPP_ */
