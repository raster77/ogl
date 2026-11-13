#ifndef NINEPATCHSPRITE_HPP_
#define NINEPATCHSPRITE_HPP_

#include "gl2d/ApiExport.hpp"

#include "gl2d/Color.hpp"
#include "gl2d/Drawable.hpp"
#include "gl2d/Math.hpp"
#include "gl2d/Rect.hpp"
#include "gl2d/Texture.hpp"
#include "gl2d/Transformable.hpp"

#include <cstdint>
#include <memory>

namespace gl2d {

/**
 * @brief A resizable panel built from a nine-sliced texture, in the style of Android's 9-patch / CSS
 * `border-image`.
 *
 * Slices `getTextureRect()` into a 3x3 grid using `setBorder`'s four inset widths: the four corner
 * cells are drawn at their exact source texel size in the destination too, regardless of `setSize`;
 * the four edge cells stretch along one axis only; the center cell stretches along both. A
 * border/frame/panel texture can therefore be resized to any target size without its corners or edge
 * patterns distorting -- exactly the case `Sprite` (which stretches its whole texture uniformly) gets
 * wrong. Shares `Sprite`'s texture/textureRect/color API otherwise.
 *
 * Its local bounding box spans from `(0, 0)` to `getSize()`, top-left anchored like
 * `RectangleShape`/`Sprite`; combine with `Transformable::setOrigin` to rotate or scale around a
 * different pivot. Draws as up to 9 batched quads through `RenderWindow::drawQuad` -- a cell whose
 * source or destination collapses to zero size (a zero-width border, or a `setSize` smaller than the
 * border sum on that axis -- see `setBorder`) is skipped rather than submitted as degenerate geometry.
 * Flipping via a negative texture rectangle (as `Sprite::setTextureRect` supports) is not supported
 * here: it would need to also mirror which border maps to which edge, so `textureRect`'s width/height
 * are assumed positive.
 */
class GL2D_API NinePatchSprite : public Drawable, public Transformable {
public:
	/**
	 * @brief Builds a nine-patch sprite with no texture set.
	 */
	NinePatchSprite();

	/**
	 * @brief Builds a nine-patch sprite from a texture, sized to the whole texture with no border
	 * (equivalent to a plain stretched `Sprite` until `setBorder` is called).
	 *
	 * @param texture Texture to slice.
	 */
	explicit NinePatchSprite(const std::shared_ptr<Texture2D>& texture);

	/**
	 * @brief Sets the source texture.
	 *
	 * The texture rectangle and size are reset to the whole new texture, and the border to zero;
	 * call `setTextureRect`/`setBorder`/`setSize` again afterwards as needed.
	 *
	 * @param newTexture New texture; an empty pointer clears it.
	 */
	void setTexture(const std::shared_ptr<Texture2D>& newTexture);

	/**
	 * @brief Gets the source texture.
	 *
	 * @return The current texture, or an empty pointer if none is set.
	 */
	const std::shared_ptr<Texture2D>& getTexture() const;

	/**
	 * @brief Sets the sub-rectangle of the texture the nine-patch grid is sliced from, in texels.
	 *
	 * The border insets (`setBorder`) are measured from this rectangle's own edges, not the whole
	 * texture -- the same relationship `Sprite::setTextureRect` has to `Sprite`'s quad. Does not
	 * change `getSize()`, which stays an independent, destination-space property.
	 *
	 * @param rect Sub-rectangle to slice, in texels; width/height are assumed positive (see class
	 * documentation).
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
	 * @brief Sets the four border widths the source rectangle is sliced by, in texels.
	 *
	 * The corner cells (`left`x`top`, `right`x`top`, `left`x`bottom`, `right`x`bottom`) are drawn at
	 * this exact texel size in the destination too, undistorted, whatever `setSize` is; only the edge
	 * and center cells stretch. If `getSize()` is smaller than `left + right` (or `top + bottom`),
	 * both insets on that axis are scaled down proportionally so they still sum to the available size
	 * -- the same clamp real 9-slice implementations apply -- rather than letting the corners overlap.
	 * The same clamp applies on the source side, against `getTextureRect()`, at draw time (the rect
	 * can still change after this call): borders summing past the rect's width or height shrink to
	 * fit it, so no cell ever samples outside the rect -- a neighboring frame, in an atlas. Negative
	 * widths are clamped to zero.
	 *
	 * @param left Left border width.
	 * @param top Top border width.
	 * @param right Right border width.
	 * @param bottom Bottom border width.
	 */
	void setBorder(int32_t left, int32_t top, int32_t right, int32_t bottom);

	/**
	 * @brief Sets all four border widths to the same value.
	 *
	 * @param uniformBorder Border width applied to all four sides.
	 */
	void setBorder(int32_t uniformBorder);

	/**
	 * @brief Gets the left border width.
	 *
	 * @return The current left border width, in texels.
	 */
	int32_t getBorderLeft() const;

	/**
	 * @brief Gets the top border width.
	 *
	 * @return The current top border width, in texels.
	 */
	int32_t getBorderTop() const;

	/**
	 * @brief Gets the right border width.
	 *
	 * @return The current right border width, in texels.
	 */
	int32_t getBorderRight() const;

	/**
	 * @brief Gets the bottom border width.
	 *
	 * @return The current bottom border width, in texels.
	 */
	int32_t getBorderBottom() const;

	/**
	 * @brief Sets the rendered size of the panel.
	 *
	 * @param newSize New width and height, in local units.
	 */
	void setSize(const Vec2& newSize);

	/**
	 * @brief Gets the rendered size of the panel.
	 *
	 * @return The size set by `setSize`, or the texture rectangle's own size if it was never called
	 * since the texture was set.
	 */
	const Vec2& getSize() const;

	/**
	 * @brief Gets the panel's bounding box in world space, for hit-testing/collision.
	 *
	 * `Transformable::getGlobalTransform()` applied to the local `(0, 0)`-`getSize()` bounding box
	 * documented above.
	 *
	 * @return The panel's world-space bounding box.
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
	 * @brief Submits this panel's up to 9 quads to the render window.
	 *
	 * @param target Render window this shape is being drawn into.
	 * @param states Extra per-draw state (e.g. a custom shader) to draw with.
	 */
	void draw(RenderWindow& target, const RenderStates& states) const override;

private:
	std::shared_ptr<Texture2D> texture;
	Color color;
	IntRect textureRect;
	Vec2 size;
	int32_t borderLeft;
	int32_t borderTop;
	int32_t borderRight;
	int32_t borderBottom;
};

} /* namespace gl2d */

#endif /* NINEPATCHSPRITE_HPP_ */
