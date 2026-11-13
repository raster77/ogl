#ifndef SPRITESHEET_HPP_
#define SPRITESHEET_HPP_

#include "gl2d/ApiExport.hpp"

#include "gl2d/Rect.hpp"
#include "gl2d/Texture.hpp"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>

namespace gl2d {

/**
 * @brief A texture cut into a regular grid of frames, and/or named sub-rectangles, in texel space.
 *
 * Covers both common ways a spritesheet is authored: a uniform grid (frames indexed row-major, top
 * to bottom, left to right, via `getFrameRect`) for tools that export fixed-size cells, and freeform
 * named regions (`setRegion`/`getRegion`) for a hand-packed atlas where frames aren't uniform. Both
 * can be used on the same sheet at once. Produces `IntRect`s for `Sprite::setTextureRect` -- it does
 * not draw anything itself, and needs no changes to `RenderWindow`.
 */
class GL2D_API SpriteSheet {
public:
	/**
	 * @brief Builds a sheet over a texture cut into a uniform grid of frames.
	 *
	 * The grid is assumed to fully tile the texture: `margin` is a border skipped once around the
	 * whole sheet, `spacing` is a gap repeated between adjacent frames (both commonly added by
	 * spritesheet-packing tools to avoid texture bleeding). The frame count derived from these fits
	 * as many whole frames as the texture size allows; any leftover partial row/column is dropped.
	 *
	 * Note that the default `margin`/`spacing` of 0 is the bleeding-prone configuration: frames then
	 * touch, and one drawn at a non-integer position or scale samples across the seam under
	 * `Texture2D`'s default `GL_LINEAR` filtering, pulling in half a texel of its neighbour. Either
	 * author the sheet with a `spacing` of at least 1, or turn the filter off with
	 * `Texture2D::setSmooth(false)`, as `examples/spritesheet` does.
	 *
	 * @param texture Texture the grid is cut from; kept alive by this sheet via shared ownership.
	 * @param frameWidth Width of one frame, in texels.
	 * @param frameHeight Height of one frame, in texels.
	 * @param margin Border skipped around the whole grid, in texels.
	 * @param spacing Gap between adjacent frames, in texels.
	 */
	SpriteSheet(std::shared_ptr<Texture2D> texture, uint32_t frameWidth, uint32_t frameHeight,
			uint32_t margin = 0, uint32_t spacing = 0);

	/**
	 * @brief Gets the texture this sheet cuts frames and regions from.
	 *
	 * @return The underlying texture.
	 */
	const std::shared_ptr<Texture2D>& getTexture() const;

	/**
	 * @brief Gets one grid frame's width.
	 *
	 * @return Frame width, in texels, as given to the constructor.
	 */
	uint32_t getFrameWidth() const;

	/**
	 * @brief Gets one grid frame's height.
	 *
	 * @return Frame height, in texels, as given to the constructor.
	 */
	uint32_t getFrameHeight() const;

	/**
	 * @brief Gets how many whole frame columns fit the texture.
	 *
	 * @return Column count, derived from the texture width, frame width, margin and spacing.
	 */
	uint32_t getColumnCount() const;

	/**
	 * @brief Gets how many whole frame rows fit the texture.
	 *
	 * @return Row count, derived from the texture height, frame height, margin and spacing.
	 */
	uint32_t getRowCount() const;

	/**
	 * @brief Gets the total number of grid frames.
	 *
	 * @return `getColumnCount() * getRowCount()`.
	 */
	std::size_t getFrameCount() const;

	/**
	 * @brief Gets one grid frame's texture rectangle.
	 *
	 * Frames are indexed row-major: index 0 is the top-left frame, incrementing moves right then
	 * wraps to the next row down.
	 *
	 * @param index Frame index.
	 * @return The frame's rectangle in texel space, or an empty rectangle if `index` is out of range
	 * (i.e. `index >= getFrameCount()`).
	 */
	IntRect getFrameRect(std::size_t index) const;

	/**
	 * @brief Names a sub-rectangle of the texture, independent of the grid.
	 *
	 * Lets an atlas mix uniform grid frames with individually placed regions (e.g. a UI icon packed
	 * next to a character's walk-cycle grid), or be addressed purely by name. Replaces any existing
	 * region with the same name.
	 *
	 * @param name Region name.
	 * @param rect Rectangle in texel space.
	 */
	void setRegion(const std::string& name, const IntRect& rect);

	/**
	 * @brief Looks up a named region.
	 *
	 * @param name Region name, as given to `setRegion`.
	 * @return The region's rectangle, or `nullptr` if no region was set under that name.
	 */
	const IntRect* getRegion(const std::string& name) const;

private:
	std::shared_ptr<Texture2D> texture;
	uint32_t frameWidth;
	uint32_t frameHeight;
	uint32_t margin;
	uint32_t spacing;
	uint32_t columns;
	uint32_t rows;
	std::unordered_map<std::string, IntRect> regions;
};

} /* namespace gl2d */

#endif /* SPRITESHEET_HPP_ */
