#ifndef IMAGEDATA_HPP_
#define IMAGEDATA_HPP_

#include "gl2d/ApiExport.hpp"

#include <cstdint>
#include <vector>

namespace gl2d {

/**
 * @brief A raw RGBA8 pixel buffer, in the style of the real Canvas 2D API's `ImageData` -- what
 * `Canvas::createImageData`/`Canvas::getImageData` return and `Canvas::putImageData` consumes.
 *
 * Unlike a `Texture2D`, this never touches the GPU: it is a plain CPU-side buffer, one 4-byte RGBA
 * pixel per texel, `getWidth() * getHeight() * 4` bytes long, row-major with row 0 first -- the top
 * row of whatever rectangle it was read from or is about to be written to, matching `Canvas`'s own
 * top-left-origin, Y-down pixel convention (the same one `RenderWindow::setScissor`'s rectangle
 * takes). Unpremultiplied, and with no notion of the fill/stroke style, transform, `globalAlpha` or
 * clip active when it is read or written: `Canvas::getImageData`/`Canvas::putImageData` read/write
 * a render target's raw pixels directly, bypassing every one of those, matching the real API's own
 * contract for both methods.
 *
 * `data` is public and directly mutable, matching the real API's own writable `Uint8ClampedArray` --
 * there is no bounds-checked pixel accessor, so an out-of-range index is the caller's own mistake to
 * avoid, the same trust `Texture2D::setData`'s raw buffer already extends to a caller.
 */
class GL2D_API ImageData {
public:
	/**
	 * @brief Allocates a fully transparent (every byte zero) pixel buffer.
	 *
	 * @param width Buffer width, in pixels; negative is clamped to 0, a departure from the real
	 * API's `createImageData` throwing on a non-positive size -- the same clamp-instead-of-throw
	 * trade `Canvas::setLineWidth` already makes for an out-of-range argument.
	 * @param height Buffer height, in pixels; clamped the same way.
	 */
	ImageData(int width, int height);

	/**
	 * @brief Gets this buffer's width.
	 *
	 * @return Width, in pixels.
	 */
	uint32_t getWidth() const;

	/**
	 * @brief Gets this buffer's height.
	 *
	 * @return Height, in pixels.
	 */
	uint32_t getHeight() const;

	/** @brief Pixel data: `getHeight()` rows of `getWidth()` RGBA pixels each, top row first. */
	std::vector<uint8_t> data;

private:
	uint32_t width;
	uint32_t height;
};

} /* namespace gl2d */

#endif /* IMAGEDATA_HPP_ */
