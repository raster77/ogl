#include "gl2d/Texture.hpp"

#include <glad/gl.h>
#include <stb_image.h>

#include <cstddef>
#include <iostream>

namespace gl2d {

/**
 * @brief Gives the number of bytes one texel occupies in a given pixel data format.
 *
 * @param dataFormat GL pixel data format (`GL_RGBA`, `GL_RGB`, `GL_RG` or `GL_RED`).
 * @return Bytes per texel, or 0 for an unknown format.
 */
static uint32_t bytesPerTexel(uint32_t dataFormat) {
	switch (dataFormat) {
		case GL_RGBA:
			return 4;
		case GL_RGB:
			return 3;
		case GL_RG:
			return 2;
		case GL_RED:
			return 1;
		default:
			return 0;
	}
}

/**
 * @brief Applies the sampling state every gl2d texture is created with.
 *
 * Assumes the texture is already bound to `GL_TEXTURE_2D`.
 */
static void applyDefaultSampling() {
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}

Texture2D::Texture2D(uint32_t width, uint32_t height, Format format) :
		rendererId(0), width(width), height(height), internalFormat(GL_RGBA8), dataFormat(GL_RGBA),
		format(format), smooth(true), repeatedX(false), repeatedY(false) {
	/* No default label on purpose, so -Wswitch (armed as -Werror=switch) flags a format added
	 * without an entry here, the same way shaderDataTypeInfo and the toGl* tables are. */
	switch (format) {
		case Format::RGBA:
			internalFormat = GL_RGBA8;
			dataFormat = GL_RGBA;
			break;
		case Format::Alpha:
			internalFormat = GL_R8;
			dataFormat = GL_RED;
			break;
		case Format::RGBA16F:
			internalFormat = GL_RGBA16F;
			dataFormat = GL_RGBA;
			break;
	}

	/* glTexImage2D with a zero dimension is legal GL and leaves rendererId nonzero, so isValid()
	 * would read true for a texture that samples nothing -- Sprite::draw and NinePatchSprite divide
	 * by getWidth()/getHeight() to build texture coordinates, so drawing one produces inf/NaN
	 * instead of a caught error at construction time. */
	if (width == 0 || height == 0) {
		std::cerr << "[gl2d] texture dimensions must be non-zero, got " << width << "x" << height
				<< std::endl;
		return;
	}

	glGenTextures(1, &rendererId);
	glBindTexture(GL_TEXTURE_2D, rendererId);

	glTexImage2D(GL_TEXTURE_2D, 0, static_cast<int>(internalFormat), static_cast<int>(width),
			static_cast<int>(height), 0, dataFormat, GL_UNSIGNED_BYTE, nullptr);

	/* A GL_RED texture samples as (r, 0, 0, 1); swizzled here to (1, 1, 1, r) so the single stored
	 * channel lands in alpha and the three color channels read as white -- exactly what expanding the
	 * same bitmap to opaque-white RGBA would have produced, but a quarter of the memory and of the
	 * upload. The loading constructor swizzles a grayscale *image* the other way, to (r, r, r, 1),
	 * because there the channel is a color rather than a coverage. */
	if (format == Format::Alpha) {
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_SWIZZLE_R, GL_ONE);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_SWIZZLE_G, GL_ONE);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_SWIZZLE_B, GL_ONE);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_SWIZZLE_A, GL_RED);
	}

	applyDefaultSampling();
}

Texture2D::Texture2D(const std::string& path) :
		rendererId(0), width(0), height(0), internalFormat(0), dataFormat(0), format(Format::RGBA),
		path(path), smooth(true), repeatedX(false), repeatedY(false) {
	int loadedWidth = 0;
	int loadedHeight = 0;
	int loadedChannels = 0;

	/* Not flipped: gl2d uses a screen-like, top-left-origin coordinate system (see View), which
	 * already matches stb_image's natural top-to-bottom row order. */
	stbi_uc* data = stbi_load(path.c_str(), &loadedWidth, &loadedHeight, &loadedChannels, 0);
	if (!data) {
		std::cerr << "[gl2d] failed to load texture: " << path << std::endl;
		return;
	}

	width = static_cast<uint32_t>(loadedWidth);
	height = static_cast<uint32_t>(loadedHeight);

	if (loadedChannels == 4) {
		internalFormat = GL_RGBA8;
		dataFormat = GL_RGBA;
	} else if (loadedChannels == 3) {
		internalFormat = GL_RGB8;
		dataFormat = GL_RGB;
	} else if (loadedChannels == 2) {
		internalFormat = GL_RG8;
		dataFormat = GL_RG;
	} else if (loadedChannels == 1) {
		internalFormat = GL_R8;
		dataFormat = GL_RED;
	} else {
		std::cerr << "[gl2d] unsupported channel count (" << loadedChannels << ") in texture: "
				<< path << std::endl;
		stbi_image_free(data);
		width = 0;
		height = 0;
		return;
	}

	glGenTextures(1, &rendererId);
	glBindTexture(GL_TEXTURE_2D, rendererId);

	/* stb_image packs rows tightly, while GL defaults to 4-byte-aligned rows: without this, any
	 * GL_RGB or GL_RED image whose width is not a multiple of 4 is read with a padded stride, which
	 * skews the image and over-reads past the end of the buffer. Restored afterwards: it is global
	 * context state that any other code sharing this context would inherit. */
	int previousAlignment = 4;
	glGetIntegerv(GL_UNPACK_ALIGNMENT, &previousAlignment);
	glPixelStorei(GL_UNPACK_ALIGNMENT, 1);

	glTexImage2D(GL_TEXTURE_2D, 0, static_cast<int>(internalFormat), loadedWidth, loadedHeight, 0,
			dataFormat, GL_UNSIGNED_BYTE, data);

	glPixelStorei(GL_UNPACK_ALIGNMENT, previousAlignment);

	/* A GL_RED texture samples as (r, 0, 0, 1) and a GL_RG one as (r, g, 0, 1), which the shared
	 * shader would turn into a pure red quad since it multiplies all four components. Swizzle
	 * grayscale to (r, r, r, 1) and grayscale+alpha to (r, r, r, g) instead. */
	if (loadedChannels == 1 || loadedChannels == 2) {
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_SWIZZLE_G, GL_RED);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_SWIZZLE_B, GL_RED);
	}
	if (loadedChannels == 2) {
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_SWIZZLE_A, GL_GREEN);
	}

	applyDefaultSampling();

	stbi_image_free(data);
}

Texture2D::~Texture2D() {
	glDeleteTextures(1, &rendererId);
}

bool Texture2D::isValid() const {
	return rendererId != 0;
}

void Texture2D::bind(uint32_t slot) const {
	glActiveTexture(GL_TEXTURE0 + slot);
	glBindTexture(GL_TEXTURE_2D, rendererId);

	/* Restored so the active unit never depends on which slot the last bind() call used -- see the
	 * Doxygen comment on this method in Texture.hpp. */
	glActiveTexture(GL_TEXTURE0);
}

void Texture2D::setData(const void* data, uint32_t size) {
	/* The upload below passes GL_UNSIGNED_BYTE: onto a half-float texture it would be read as float
	 * bits, and the size check (4 bytes per texel) would not even match its real 8. */
	if (format == Format::RGBA16F) {
		std::cerr << "[gl2d] setData is not supported on a Format::RGBA16F texture" << std::endl;
		return;
	}

	if (rendererId == 0 || !data) {
		std::cerr << "[gl2d] setData called with no data, or on a texture that failed to load"
				<< std::endl;
		return;
	}

	/* glTexSubImage2D always reads a full width x height image, whatever `size` says: a smaller
	 * buffer would be read past its end, so reject the call rather than corrupt memory. Computed in
	 * std::size_t, not uint32_t: a texture past ~32k x 32k RGBA overflows a 32-bit product, which
	 * would otherwise wrap around and validate a `size` far too small for the real upload. */
	std::size_t expectedSize = static_cast<std::size_t>(width) * height * bytesPerTexel(dataFormat);
	if (static_cast<std::size_t>(size) != expectedSize) {
		std::cerr << "[gl2d] setData expects " << expectedSize << " bytes for this " << width << "x"
				<< height << " texture, got " << size << std::endl;
		return;
	}

	glBindTexture(GL_TEXTURE_2D, rendererId);

	/* Same tight-row packing as the loading constructor, and restored the same way. */
	int previousAlignment = 4;
	glGetIntegerv(GL_UNPACK_ALIGNMENT, &previousAlignment);
	glPixelStorei(GL_UNPACK_ALIGNMENT, 1);

	glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, static_cast<int>(width), static_cast<int>(height),
			dataFormat, GL_UNSIGNED_BYTE, data);

	glPixelStorei(GL_UNPACK_ALIGNMENT, previousAlignment);

	/* glTexSubImage2D only writes level 0: on an already-mipmapped texture, levels 1..N would keep
	 * the previous image and every minified sample would read stale data -- silently, since level 0
	 * (and so any 1:1 inspection) looks correct. Regenerating here is what makes setData/setMipmapped
	 * order-independent, the same way setSmooth/setMipmapped already are. */
	if (mipmapped) {
		glGenerateMipmap(GL_TEXTURE_2D);
	}
}

void Texture2D::setSubData(uint32_t x, uint32_t y, uint32_t width, uint32_t height, const void* data,
		uint32_t size) {
	/* The upload below passes GL_UNSIGNED_BYTE: onto a half-float texture it would be read as float
	 * bits, and the size check (4 bytes per texel) would not even match its real 8. */
	if (format == Format::RGBA16F) {
		std::cerr << "[gl2d] setSubData is not supported on a Format::RGBA16F texture" << std::endl;
		return;
	}

	if (rendererId == 0 || !data) {
		std::cerr << "[gl2d] setSubData called with no data, or on a texture that failed to load"
				<< std::endl;
		return;
	}

	/* Same reasoning as setData's own bounds check: a rectangle reaching past this texture's edges,
	 * or a buffer smaller than width * height texels, would otherwise be read past its end. */
	if (static_cast<uint64_t>(x) + width > this->width || static_cast<uint64_t>(y) + height > this->height) {
		std::cerr << "[gl2d] setSubData rectangle (" << x << ", " << y << ", " << width << "x" << height
				<< ") is out of bounds for this " << this->width << "x" << this->height << " texture"
				<< std::endl;
		return;
	}

	std::size_t expectedSize = static_cast<std::size_t>(width) * height * bytesPerTexel(dataFormat);
	if (static_cast<std::size_t>(size) != expectedSize) {
		std::cerr << "[gl2d] setSubData expects " << expectedSize << " bytes for a " << width << "x"
				<< height << " rectangle, got " << size << std::endl;
		return;
	}

	glBindTexture(GL_TEXTURE_2D, rendererId);

	/* Same tight-row packing as setData/the loading constructor, and restored the same way. */
	int previousAlignment = 4;
	glGetIntegerv(GL_UNPACK_ALIGNMENT, &previousAlignment);
	glPixelStorei(GL_UNPACK_ALIGNMENT, 1);

	glTexSubImage2D(GL_TEXTURE_2D, 0, static_cast<int>(x), static_cast<int>(y), static_cast<int>(width),
			static_cast<int>(height), dataFormat, GL_UNSIGNED_BYTE, data);

	glPixelStorei(GL_UNPACK_ALIGNMENT, previousAlignment);

	/* Same reasoning as setData: a mipmapped texture's levels 1..N would otherwise keep stale data
	 * for whatever this call just changed at level 0. */
	if (mipmapped) {
		glGenerateMipmap(GL_TEXTURE_2D);
	}
}

uint32_t Texture2D::getWidth() const {
	return width;
}

uint32_t Texture2D::getHeight() const {
	return height;
}

IntRect Texture2D::getBounds() const {
	return IntRect(0, 0, static_cast<int32_t>(width), static_cast<int32_t>(height));
}

Texture2D::Format Texture2D::getFormat() const {
	return format;
}

const std::string& Texture2D::getPath() const {
	return path;
}

uint32_t Texture2D::getRendererId() const {
	return rendererId;
}

void Texture2D::setSmooth(bool smooth) {
	this->smooth = smooth;
	if (rendererId == 0) {
		return;
	}

	glBindTexture(GL_TEXTURE_2D, rendererId);
	int magFilter = smooth ? GL_LINEAR : GL_NEAREST;
	/* Minification alone picks a mip-aware filter when mipmapped is set, so setSmooth/setMipmapped
	 * compose correctly regardless of call order. */
	int minFilter = mipmapped ? (smooth ? GL_LINEAR_MIPMAP_LINEAR : GL_NEAREST_MIPMAP_NEAREST) : magFilter;
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, minFilter);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, magFilter);
}

bool Texture2D::isSmooth() const {
	return smooth;
}

void Texture2D::setMipmapped(bool mipmapped) {
	this->mipmapped = mipmapped;
	if (rendererId == 0) {
		return;
	}

	glBindTexture(GL_TEXTURE_2D, rendererId);
	if (mipmapped) {
		glGenerateMipmap(GL_TEXTURE_2D);
	}

	int minFilter = mipmapped ? (smooth ? GL_LINEAR_MIPMAP_LINEAR : GL_NEAREST_MIPMAP_NEAREST)
			: (smooth ? GL_LINEAR : GL_NEAREST);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, minFilter);
}

bool Texture2D::isMipmapped() const {
	return mipmapped;
}

void Texture2D::setRepeat(bool repeat) {
	setRepeat(repeat, repeat);
}

void Texture2D::setRepeat(bool repeatX, bool repeatY) {
	repeatedX = repeatX;
	repeatedY = repeatY;
	if (rendererId == 0) {
		return;
	}

	glBindTexture(GL_TEXTURE_2D, rendererId);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, repeatX ? GL_REPEAT : GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, repeatY ? GL_REPEAT : GL_CLAMP_TO_EDGE);
}

bool Texture2D::isRepeated() const {
	return repeatedX && repeatedY;
}

bool Texture2D::isRepeatedX() const {
	return repeatedX;
}

bool Texture2D::isRepeatedY() const {
	return repeatedY;
}

bool Texture2D::operator==(const Texture2D& other) const {
	/* Id 0 is not a texture but the "no texture" sentinel every failed load carries, so two invalid
	 * textures must not compare equal -- otherwise the batcher would merge unrelated sprites into a
	 * single slot. */
	return rendererId != 0 && rendererId == other.rendererId;
}

void Texture2D::setPixelsFlipped(bool flipped) {
	pixelsFlipped = flipped;
}

bool Texture2D::arePixelsFlipped() const {
	return pixelsFlipped;
}

} /* namespace gl2d */
