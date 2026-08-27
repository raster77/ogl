#include "gl2d/SpriteSheet.hpp"

namespace gl2d {

namespace {

/* Number of whole cells (size `cellSize`, separated by `gap`) that fit in `extent` once `border` is
 * removed from both ends -- shared by column and row derivation. Guards every operand that could be
 * zero rather than trusting the caller, since a spritesheet built with frameWidth/frameHeight of 0
 * (or a texture too small for its margin) is invalid input, not a logic bug worth crashing over.
 * The arithmetic widens to 64 bits so those guards actually hold: `2 * border`, `cellSize + gap`
 * and `usableExtent + gap` all wrap around in uint32_t, and a wrapped `cellSize + gap` would
 * divide by zero rather than yield the intended zero frames. */
uint32_t cellCount(uint32_t extent, uint32_t border, uint32_t cellSize, uint32_t gap) {
	uint64_t borders = 2 * static_cast<uint64_t>(border);
	if (cellSize == 0 || extent <= borders) {
		return 0;
	}

	uint64_t usableExtent = extent - borders;
	return static_cast<uint32_t>((usableExtent + gap) / (static_cast<uint64_t>(cellSize) + gap));
}

} /* namespace */

SpriteSheet::SpriteSheet(std::shared_ptr<Texture2D> texture, uint32_t frameWidth, uint32_t frameHeight,
		uint32_t margin, uint32_t spacing) :
		texture(std::move(texture)), frameWidth(frameWidth), frameHeight(frameHeight), margin(margin),
		spacing(spacing), columns(0), rows(0) {
	if (this->texture) {
		columns = cellCount(this->texture->getWidth(), margin, frameWidth, spacing);
		rows = cellCount(this->texture->getHeight(), margin, frameHeight, spacing);
	}
}

const std::shared_ptr<Texture2D>& SpriteSheet::getTexture() const {
	return texture;
}

uint32_t SpriteSheet::getFrameWidth() const {
	return frameWidth;
}

uint32_t SpriteSheet::getFrameHeight() const {
	return frameHeight;
}

uint32_t SpriteSheet::getColumnCount() const {
	return columns;
}

uint32_t SpriteSheet::getRowCount() const {
	return rows;
}

std::size_t SpriteSheet::getFrameCount() const {
	return static_cast<std::size_t>(columns) * static_cast<std::size_t>(rows);
}

IntRect SpriteSheet::getFrameRect(std::size_t index) const {
	if (columns == 0 || index >= getFrameCount()) {
		return IntRect();
	}

	uint32_t column = static_cast<uint32_t>(index % columns);
	uint32_t row = static_cast<uint32_t>(index / columns);

	int32_t left = static_cast<int32_t>(margin + column * (frameWidth + spacing));
	int32_t top = static_cast<int32_t>(margin + row * (frameHeight + spacing));

	return IntRect(left, top, static_cast<int32_t>(frameWidth), static_cast<int32_t>(frameHeight));
}

void SpriteSheet::setRegion(const std::string& name, const IntRect& rect) {
	regions[name] = rect;
}

const IntRect* SpriteSheet::getRegion(const std::string& name) const {
	auto it = regions.find(name);
	return it == regions.end() ? nullptr : &it->second;
}

} /* namespace gl2d */
