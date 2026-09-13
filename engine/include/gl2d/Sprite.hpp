#ifndef SPRITE_HPP_
#define SPRITE_HPP_

#include "gl2d/Color.hpp"
#include "gl2d/Drawable.hpp"
#include "gl2d/Rect.hpp"
#include "gl2d/Texture.hpp"
#include "gl2d/Transformable.hpp"

#include <memory>

namespace gl2d {

/**
 * @brief A textured quad, in the style of SFML's `sf::Sprite`.
 *
 * Its local size matches its texture rectangle's size in texels (the whole texture by default, see
 * `setTextureRect`); combine with `Transformable::setScale` to resize it, and
 * `Transformable::setOrigin` to rotate or scale around a different pivot.
 */
class Sprite : public Drawable, public Transformable {
public:
	/**
	 * @brief Builds a sprite with no texture set.
	 */
	Sprite();

	/**
	 * @brief Builds a sprite from a texture.
	 *
	 * @param texture Texture to display.
	 */
	explicit Sprite(const std::shared_ptr<Texture2D>& texture);

	/**
	 * @brief Sets the displayed texture.
	 *
	 * The texture rectangle is reset to the whole new texture; call `setTextureRect` afterwards to
	 * pick a sub-rectangle again, e.g. after swapping in a spritesheet.
	 *
	 * @param newTexture New texture; an empty pointer clears it.
	 */
	void setTexture(const std::shared_ptr<Texture2D>& newTexture);

	/**
	 * @brief Gets the displayed texture.
	 *
	 * @return The current texture, or an empty pointer if none is set.
	 */
	const std::shared_ptr<Texture2D>& getTexture() const;

	/**
	 * @brief Sets the sub-rectangle of the texture to display, in texels.
	 *
	 * Lets a sprite show one frame of a spritesheet/atlas instead of the whole texture -- pass a
	 * different rectangle each frame to animate. A negative width or height flips the sprite along
	 * that axis while keeping its local bounding box positive-sized, the same trick `sf::IntRect`
	 * supports in SFML.
	 *
	 * @param rect Sub-rectangle to sample, in texels.
	 */
	void setTextureRect(const IntRect& rect);

	/**
	 * @brief Gets the current texture sub-rectangle.
	 *
	 * @return The rectangle set by `setTextureRect`, or the whole texture's bounds if it was never
	 * called since the texture was set.
	 */
	const IntRect& getTextureRect() const;

	/**
	 * @brief Gets the sprite's bounding box in world space, for hit-testing/collision.
	 *
	 * `Transformable::getGlobalTransform()` applied to the local `(0, 0)`-sized box `getTextureRect()`
	 * describes (its width/height, made positive -- see `setTextureRect`).
	 *
	 * @return The sprite's world-space bounding box.
	 */
	FloatRect getGlobalBounds() const;

	/**
	 * @brief Sets the tint color, multiplied with the texture's own colors.
	 *
	 * @param newColor New tint color.
	 */
	void setColor(const Color& newColor);

	/**
	 * @brief Gets the tint color.
	 *
	 * @return The current tint color.
	 */
	const Color& getColor() const;

protected:
	/**
	 * @brief Submits this sprite's quad to the render window.
	 *
	 * @param target Render window this shape is being drawn into.
	 * @param states Extra per-draw state (e.g. a custom shader) to draw with.
	 */
	void draw(RenderWindow& target, const RenderStates& states) const override;

private:
	std::shared_ptr<Texture2D> texture;
	Color color;
	IntRect textureRect;
};

} /* namespace gl2d */

#endif /* SPRITE_HPP_ */
