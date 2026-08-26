#ifndef TEXTURE_HPP_
#define TEXTURE_HPP_

#include <cstdint>
#include <string>

namespace gl2d {

/**
 * @brief An OpenGL 2D texture, either allocated empty or loaded from an image file.
 *
 * Both constructors issue OpenGL calls directly, so a `RenderWindow` must already exist (and be
 * the current context -- see `RenderWindow`'s own context-switching, which every drawing method
 * goes through automatically) before constructing one: there is no lazy/deferred creation. The
 * texture belongs to the OpenGL context that was current when it was built, and deleting it needs
 * that context to still exist: destroy every `Texture2D` before the `RenderWindow` that owns the
 * context -- declaring it after the window is enough, since destruction runs in reverse order.
 */
class Texture2D {
public:
	/**
	 * @brief Allocates an empty RGBA texture.
	 *
	 * @param width Texture width, in texels.
	 * @param height Texture height, in texels.
	 */
	Texture2D(uint32_t width, uint32_t height);

	/**
	 * @brief Loads a texture from an image file (PNG, JPEG, ...) via stb_image.
	 *
	 * Grayscale (1 channel) and grayscale+alpha (2 channels) images are swizzled so they sample like
	 * RGB(A) ones. On failure -- unreadable file, or an unsupported channel count -- an error is logged
	 * to `std::cerr` and the texture is left invalid (renderer id 0).
	 *
	 * @param path Path to the image file.
	 */
	explicit Texture2D(const std::string& path);

	/**
	 * @brief Deletes the underlying OpenGL texture.
	 */
	~Texture2D();

	Texture2D(const Texture2D&) = delete;
	Texture2D& operator=(const Texture2D&) = delete;

	/**
	 * @brief Tells whether the underlying OpenGL texture was created successfully.
	 *
	 * @return `true` if this texture can be bound and sampled, `false` if loading it failed.
	 */
	bool isValid() const;

	/**
	 * @brief Binds this texture to a texture unit.
	 *
	 * Leaves texture unit 0 active afterwards, regardless of `slot`: a caller relying on the
	 * currently-active unit after this call (another `glBindTexture`, `setSmooth`, `setRepeat`, ...)
	 * would otherwise silently write into whichever slot this bind last used.
	 *
	 * @param slot Texture unit index (`GL_TEXTURE0 + slot`).
	 */
	void bind(uint32_t slot = 0) const;

	/**
	 * @brief Replaces this texture's pixel data.
	 *
	 * The whole texture is always replaced, so a partial buffer would be read past its end: a size
	 * that doesn't match is reported on `std::cerr` and the call is ignored.
	 *
	 * @param data Pixel data, matching this texture's format and full width/height.
	 * @param size Data size, in bytes; must be exactly `getWidth() * getHeight() * bytes-per-texel`.
	 */
	void setData(const void* data, uint32_t size);

	/**
	 * @brief Gets this texture's width.
	 *
	 * @return Width, in texels.
	 */
	uint32_t getWidth() const;

	/**
	 * @brief Gets this texture's height.
	 *
	 * @return Height, in texels.
	 */
	uint32_t getHeight() const;

	/**
	 * @brief Gets the path this texture was loaded from.
	 *
	 * @return The path given to the loading constructor, or an empty string for a texture allocated
	 * empty.
	 */
	const std::string& getPath() const;

	/**
	 * @brief Gets the underlying OpenGL texture id.
	 *
	 * @return The renderer id.
	 */
	uint32_t getRendererId() const;

	/**
	 * @brief Sets whether this texture is sampled with linear filtering.
	 *
	 * Textures are smooth (`GL_LINEAR` min/mag filtering) by default; pixel art typically wants
	 * `false` (`GL_NEAREST`) instead, to keep texel edges crisp when scaled. A no-op if this texture
	 * failed to load.
	 *
	 * @param smooth `true` for linear filtering, `false` for nearest.
	 */
	void setSmooth(bool smooth);

	/**
	 * @brief Tells whether this texture is sampled with linear filtering.
	 *
	 * @return `true` if smooth (linear filtering), `false` if nearest.
	 */
	bool isSmooth() const;

	/**
	 * @brief Sets whether this texture wraps by repeating instead of clamping to its edge.
	 *
	 * Textures clamp to their edge (`GL_CLAMP_TO_EDGE`) by default; tiling a texture across a mesh
	 * (e.g. a tilemap) needs `true` (`GL_REPEAT`) instead. A no-op if this texture failed to load.
	 *
	 * @param repeat `true` to repeat, `false` to clamp to edge.
	 */
	void setRepeat(bool repeat);

	/**
	 * @brief Tells whether this texture wraps by repeating instead of clamping to its edge.
	 *
	 * @return `true` if repeating, `false` if clamping to edge.
	 */
	bool isRepeated() const;

	/**
	 * @brief Compares two textures by their underlying OpenGL texture id.
	 *
	 * Invalid textures (see `isValid`) never compare equal, not even to themselves: they wrap no
	 * OpenGL texture at all.
	 *
	 * @param other Texture to compare with.
	 * @return `true` if both wrap the same, valid OpenGL texture.
	 */
	bool operator==(const Texture2D& other) const;

	/**
	 * @brief Marks whether this texture's rows are stored bottom-to-top rather than top-to-bottom.
	 *
	 * Not for general use: `RenderTexture` sets this on its color attachment, since that texture's
	 * texel row 0 corresponds to the *bottom* of the scene it was rendered from (a consequence of its
	 * default view's Y-flipped projection -- see `RenderTexture.hpp`), unlike a `Texture2D` loaded
	 * from a file. `RenderWindow::drawQuad` reads this to flip texture coordinates so the two behave
	 * the same way behind `Sprite`.
	 *
	 * @param flipped `true` if row 0 is the bottom row.
	 */
	void setPixelsFlipped(bool flipped);

	/**
	 * @brief Tells whether this texture's rows are stored bottom-to-top rather than top-to-bottom.
	 *
	 * @return `true` if row 0 is the bottom row. `false` for any texture loaded from a file.
	 */
	bool arePixelsFlipped() const;

private:
	uint32_t rendererId;
	uint32_t width;
	uint32_t height;
	uint32_t internalFormat;
	uint32_t dataFormat;
	std::string path;
	bool smooth;
	bool repeated;
	bool pixelsFlipped = false;
};

} /* namespace gl2d */

#endif /* TEXTURE_HPP_ */
