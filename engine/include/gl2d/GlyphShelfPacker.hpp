#ifndef GLYPHSHELFPACKER_HPP_
#define GLYPHSHELFPACKER_HPP_

#include "gl2d/ApiExport.hpp"

#include "gl2d/Math.hpp"

#include <cstdint>
#include <vector>

namespace gl2d {

/**
 * @brief Packs glyph bitmaps one at a time into a square single-channel atlas, row by row.
 *
 * Internal-only helper shared by `Font` (for its `EXTRA_CODEPOINTS`, packed into the rows
 * `stbtt_BakeFontBitmap` left unused) and `SdfFont` (for every glyph, since `stbtt_GetCodepointSDF`
 * has no font-wide equivalent to that bake) -- deliberately left out of `Gl2d.hpp`, like `Utf8.hpp`.
 *
 * A simple shelf packer: glyphs are placed left to right along the current row, and a glyph that no
 * longer fits the row's remaining width starts a new row just below the tallest glyph of the
 * previous one. `gap` pixels are left between neighbors on both axes, so `GL_LINEAR` sampling at a
 * quad's texCoord edge never picks up a neighboring glyph's texels.
 */
class GL2D_API GlyphShelfPacker {
public:
	/**
	 * @brief Outcome of one `pack` call.
	 */
	enum class Result {
		/** @brief The bitmap was copied into the atlas and its texture coordinates written. */
		Packed,

		/** @brief The bitmap is wider or taller than the whole atlas; nothing was written. */
		TooLarge,

		/** @brief The bitmap does not fit in the atlas's remaining rows; nothing was written. */
		AtlasFull,
	};

	/**
	 * @brief Builds a packer over an atlas, starting at the left edge of a given row.
	 *
	 * @param atlas Atlas bitmap, `atlasSize * atlasSize` bytes, row-major; must outlive the packer.
	 * @param atlasSize Width and height of the atlas, in pixels.
	 * @param gap Empty pixels left between two packed glyphs, on both axes.
	 * @param firstRowY Top of the first row, in pixels -- nonzero to pack below rows already used.
	 */
	GlyphShelfPacker(std::vector<uint8_t>& atlas, uint32_t atlasSize, uint32_t gap, uint32_t firstRowY = 0);

	/**
	 * @brief Copies one glyph bitmap into the next free slot of the atlas.
	 *
	 * @param bitmap Glyph bitmap, `width * height` bytes, row-major.
	 * @param width Bitmap width, in pixels; must be positive.
	 * @param height Bitmap height, in pixels; must be positive.
	 * @param texCoordMin Receives the slot's top-left texture coordinate, on `Result::Packed` only.
	 * @param texCoordMax Receives the slot's bottom-right texture coordinate, on `Result::Packed` only.
	 * @return Whether the glyph was packed, and if not, why.
	 */
	Result pack(const unsigned char* bitmap, uint32_t width, uint32_t height, Vec2& texCoordMin, Vec2& texCoordMax);

private:
	std::vector<uint8_t>& atlas;
	uint32_t atlasSize;
	uint32_t gap;
	uint32_t penX;
	uint32_t penY;
	uint32_t rowHeight;
};

} /* namespace gl2d */

#endif /* GLYPHSHELFPACKER_HPP_ */
