#include "gl2d/GlyphShelfPacker.hpp"

#include <algorithm>

namespace gl2d {

GlyphShelfPacker::GlyphShelfPacker(std::vector<uint8_t>& atlas, uint32_t atlasSize, uint32_t gap,
		uint32_t firstRowY) :
		atlas(atlas), atlasSize(atlasSize), gap(gap), penX(0), penY(firstRowY), rowHeight(0) {
}

GlyphShelfPacker::Result GlyphShelfPacker::pack(const unsigned char* bitmap, uint32_t width, uint32_t height,
		Vec2& texCoordMin, Vec2& texCoordMax) {
	/* Checked before the shelf logic below, which can only move a glyph to a fresh row: a glyph wider
	 * than the whole atlas would still not fit after that reset, and the copy loop further down would
	 * run past the end of its row -- and, on the last row, past the end of the atlas. */
	if (width > atlasSize || height > atlasSize) {
		return Result::TooLarge;
	}

	/* Worked out in locals and committed only once the glyph is known to fit: moving to a fresh row
	 * for a glyph that is then rejected would close the current one, and every later, smaller glyph
	 * that still fits at its end would be refused too (TextureAtlas::place had the same bug). */
	uint32_t x = penX;
	uint32_t y = penY;
	uint32_t currentRowHeight = rowHeight;
	if (x + width > atlasSize) {
		x = 0;
		y += currentRowHeight + gap;
		currentRowHeight = 0;
	}

	if (y + height > atlasSize) {
		return Result::AtlasFull;
	}

	penX = x;
	penY = y;
	rowHeight = currentRowHeight;
	for (uint32_t row = 0; row < height; ++row) {
		std::copy_n(bitmap + static_cast<size_t>(row) * width, width,
				atlas.begin() + static_cast<ptrdiff_t>(static_cast<size_t>(penY + row) * atlasSize + penX));
	}

	float size = static_cast<float>(atlasSize);
	texCoordMin = Vec2(static_cast<float>(penX) / size, static_cast<float>(penY) / size);
	texCoordMax = Vec2(static_cast<float>(penX + width) / size, static_cast<float>(penY + height) / size);

	penX += width + gap;
	rowHeight = std::max(rowHeight, height);

	return Result::Packed;
}

} /* namespace gl2d */
