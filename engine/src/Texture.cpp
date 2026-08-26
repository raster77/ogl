#include "gl2d/Texture.hpp"

#include <glad/gl.h>
#include <stb_image.h>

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

Texture2D::Texture2D(uint32_t width, uint32_t height) :
		rendererId(0), width(width), height(height), internalFormat(GL_RGBA8), dataFormat(GL_RGBA),
		smooth(true), repeated(false) {
	glGenTextures(1, &rendererId);
	glBindTexture(GL_TEXTURE_2D, rendererId);

	glTexImage2D(GL_TEXTURE_2D, 0, static_cast<int>(internalFormat), static_cast<int>(width),
			static_cast<int>(height), 0, dataFormat, GL_UNSIGNED_BYTE, nullptr);

	applyDefaultSampling();
}

Texture2D::Texture2D(const std::string& path) :
		rendererId(0), width(0), height(0), internalFormat(0), dataFormat(0), path(path), smooth(true),
		repeated(false) {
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
	if (rendererId == 0 || !data) {
		std::cerr << "[gl2d] setData called with no data, or on a texture that failed to load"
				<< std::endl;
		return;
	}

	/* glTexSubImage2D always reads a full width x height image, whatever `size` says: a smaller
	 * buffer would be read past its end, so reject the call rather than corrupt memory. */
	uint32_t expectedSize = width * height * bytesPerTexel(dataFormat);
	if (size != expectedSize) {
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
}

uint32_t Texture2D::getWidth() const {
	return width;
}

uint32_t Texture2D::getHeight() const {
	return height;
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
	int filter = smooth ? GL_LINEAR : GL_NEAREST;
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
}

bool Texture2D::isSmooth() const {
	return smooth;
}

void Texture2D::setRepeat(bool repeat) {
	repeated = repeat;
	if (rendererId == 0) {
		return;
	}

	glBindTexture(GL_TEXTURE_2D, rendererId);
	int wrap = repeat ? GL_REPEAT : GL_CLAMP_TO_EDGE;
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, wrap);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, wrap);
}

bool Texture2D::isRepeated() const {
	return repeated;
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
