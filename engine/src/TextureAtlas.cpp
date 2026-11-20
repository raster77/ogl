#include "gl2d/TextureAtlas.hpp"

#include <stb_image.h>

#include <algorithm>
#include <iostream>
#include <vector>

namespace gl2d {

TextureAtlas::TextureAtlas(uint32_t size, uint32_t gap, uint32_t extrude) :
		texture(std::make_shared<Texture2D>(size, size)), size(size), gap(gap), extrude(extrude), penX(0),
		penY(0), rowHeight(0) {
	/* Texture2D's empty-allocating constructor leaves the driver's own uninitialized content in
	 * place; without this, whatever gap is left between packed images (or never packed at all)
	 * would sample as driver-defined garbage rather than transparent black. */
	if (texture->isValid()) {
		std::vector<uint8_t> blank(static_cast<std::size_t>(size) * size * 4, 0);
		texture->setData(blank.data(), static_cast<uint32_t>(blank.size()));
	}
}

bool TextureAtlas::place(const std::string& name, uint32_t width, uint32_t height, IntRect& outRect) {
	if (width == 0 || height == 0) {
		std::cerr << "[gl2d] TextureAtlas::addImage: \"" << name << "\" has a zero dimension" << std::endl;
		return false;
	}

	/* Everything below packs the image together with its extruded border. */
	uint32_t paddedWidth = width + 2 * extrude;
	uint32_t paddedHeight = height + 2 * extrude;

	/* Checked before the shelf logic below, which can only move an image to a fresh row: one wider
	 * or taller than the whole atlas would still not fit after that reset. */
	if (paddedWidth > size || paddedHeight > size) {
		std::cerr << "[gl2d] TextureAtlas::addImage: \"" << name << "\" (" << width << "x" << height;
		if (extrude > 0) {
			std::cerr << ", plus " << extrude << " texel(s) of extrusion per side";
		}
		std::cerr << ") is larger than the atlas (" << size << "x" << size << ")" << std::endl;
		return false;
	}

	/* The row break is worked out in locals and committed only once the image is known to fit: a
	 * rejected image must not close the current row, or the space left at its end would be lost to
	 * every later, smaller image. */
	uint32_t x = penX;
	uint32_t y = penY;
	uint32_t shelfHeight = rowHeight;
	if (x + paddedWidth > size) {
		x = 0;
		y += rowHeight + gap;
		shelfHeight = 0;
	}

	if (y + paddedHeight > size) {
		std::cerr << "[gl2d] TextureAtlas::addImage: atlas is full, \"" << name << "\" does not fit"
				<< std::endl;
		return false;
	}

	outRect = IntRect(static_cast<int32_t>(x + extrude), static_cast<int32_t>(y + extrude),
			static_cast<int32_t>(width), static_cast<int32_t>(height));

	penX = x + paddedWidth + gap;
	penY = y;
	rowHeight = std::max(shelfHeight, paddedHeight);

	return true;
}

bool TextureAtlas::addPixels(const std::string& name, const uint8_t* rgba, uint32_t width, uint32_t height) {
	/* Checked before place() reserves anything. Past these, setSubData's only remaining failure modes
	 * (a rectangle off the texture, a size mismatch) cannot happen: place() keeps the rectangle inside
	 * the atlas and the size is computed from it. So a region is only ever recorded for pixels that
	 * really were uploaded. */
	if (!texture->isValid()) {
		std::cerr << "[gl2d] TextureAtlas::addImage: the atlas texture failed to allocate, \"" << name
				<< "\" was not added" << std::endl;
		return false;
	}
	if (!rgba) {
		std::cerr << "[gl2d] TextureAtlas::addImage: \"" << name << "\" has no pixel data" << std::endl;
		return false;
	}

	IntRect rect;
	if (!place(name, width, height, rect)) {
		return false;
	}

	/* Replacing is the documented behavior, but the old region stays allocated in the atlas,
	 * unreachable: say so rather than leak the space silently. */
	if (regions.find(name) != regions.end()) {
		std::cerr << "[gl2d] TextureAtlas: '" << name
				<< "' already exists; the name now points at the new image and the old region's space is lost"
				<< std::endl;
	}

	if (extrude == 0) {
		texture->setSubData(static_cast<uint32_t>(rect.left), static_cast<uint32_t>(rect.top), width, height,
				rgba, width * height * 4);
	} else {
		/* The image and its border go up in one upload: each padded texel copies the image texel it
		 * clamps to, which repeats the edge rows/columns outward and fills each corner with the
		 * corresponding corner texel. */
		uint32_t paddedWidth = width + 2 * extrude;
		uint32_t paddedHeight = height + 2 * extrude;
		std::vector<uint8_t> padded(static_cast<std::size_t>(paddedWidth) * paddedHeight * 4);
		for (uint32_t y = 0; y < paddedHeight; ++y) {
			uint32_t sourceY = std::min(std::max(y, extrude) - extrude, height - 1);
			for (uint32_t x = 0; x < paddedWidth; ++x) {
				uint32_t sourceX = std::min(std::max(x, extrude) - extrude, width - 1);
				std::copy_n(rgba + (static_cast<std::size_t>(sourceY) * width + sourceX) * 4, 4,
						padded.begin() + static_cast<std::ptrdiff_t>((static_cast<std::size_t>(y) * paddedWidth + x) * 4));
			}
		}
		texture->setSubData(static_cast<uint32_t>(rect.left) - extrude, static_cast<uint32_t>(rect.top) - extrude,
				paddedWidth, paddedHeight, padded.data(), static_cast<uint32_t>(padded.size()));
	}
	regions[name] = rect;

	return true;
}

bool TextureAtlas::addImage(const std::string& name, const std::string& path) {
	int fileWidth = 0;
	int fileHeight = 0;
	int fileChannels = 0;

	stbi_uc* data = stbi_load(path.c_str(), &fileWidth, &fileHeight, &fileChannels, 4);
	if (!data) {
		std::cerr << "[gl2d] TextureAtlas::addImage: failed to load image: " << path << std::endl;
		return false;
	}

	bool packed = addPixels(name, data, static_cast<uint32_t>(fileWidth), static_cast<uint32_t>(fileHeight));

	stbi_image_free(data);
	return packed;
}

bool TextureAtlas::addImage(const std::string& name, const std::string& path, const IntRect& sourceRect) {
	int fileWidth = 0;
	int fileHeight = 0;
	int fileChannels = 0;

	stbi_uc* data = stbi_load(path.c_str(), &fileWidth, &fileHeight, &fileChannels, 4);
	if (!data) {
		std::cerr << "[gl2d] TextureAtlas::addImage: failed to load image: " << path << std::endl;
		return false;
	}

	bool packed = false;
	if (sourceRect.left < 0 || sourceRect.top < 0 || sourceRect.width <= 0 || sourceRect.height <= 0
			|| sourceRect.left + sourceRect.width > fileWidth
			|| sourceRect.top + sourceRect.height > fileHeight) {
		std::cerr << "[gl2d] TextureAtlas::addImage: source rectangle is out of bounds for \"" << path
				<< "\" (" << fileWidth << "x" << fileHeight << ")" << std::endl;
	} else {
		/* The crop's rows aren't contiguous in the loaded buffer (each is fileWidth texels apart, not
		 * sourceRect.width), so they're gathered into a tightly packed buffer here rather than handed
		 * to setSubData with a stride it has no parameter for. */
		uint32_t cropWidth = static_cast<uint32_t>(sourceRect.width);
		uint32_t cropHeight = static_cast<uint32_t>(sourceRect.height);
		std::vector<uint8_t> cropped(static_cast<std::size_t>(cropWidth) * cropHeight * 4);
		for (uint32_t row = 0; row < cropHeight; ++row) {
			const stbi_uc* src = data
					+ (static_cast<std::size_t>(sourceRect.top + static_cast<int32_t>(row)) * fileWidth
							+ static_cast<std::size_t>(sourceRect.left)) * 4;
			std::copy_n(src, static_cast<std::size_t>(cropWidth) * 4,
					cropped.begin() + static_cast<std::ptrdiff_t>(static_cast<std::size_t>(row) * cropWidth * 4));
		}

		packed = addPixels(name, cropped.data(), cropWidth, cropHeight);
	}

	stbi_image_free(data);
	return packed;
}

bool TextureAtlas::addImage(const std::string& name, const ImageData& image) {
	/* ImageData::data is a public vector: a caller can resize or clear it without the stored
	 * dimensions following, and setSubData would then read past its end. */
	if (image.data.size() != static_cast<std::size_t>(image.getWidth()) * image.getHeight() * 4) {
		std::cerr << "[gl2d] TextureAtlas::addImage: \"" << name << "\" has " << image.data.size()
				<< " bytes of pixel data, expected " << image.getWidth() << "x" << image.getHeight() << "x4"
				<< std::endl;
		return false;
	}

	return addPixels(name, image.data.data(), image.getWidth(), image.getHeight());
}

const std::shared_ptr<Texture2D>& TextureAtlas::getTexture() const {
	return texture;
}

const IntRect* TextureAtlas::getRegion(const std::string& name) const {
	auto it = regions.find(name);
	return it == regions.end() ? nullptr : &it->second;
}

} /* namespace gl2d */
