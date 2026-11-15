#ifndef TEXTURE_HPP_
#define TEXTURE_HPP_

#include "gl2d/ApiExport.hpp"

#include "gl2d/Rect.hpp"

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
class GL2D_API Texture2D {
public:
	/**
	 * @brief Pixel format an empty texture is allocated with.
	 */
	enum class Format {
		/** @brief Four 8-bit channels, sampled as they are stored. */
		RGBA,

		/** @brief One 8-bit channel, sampled as `(1, 1, 1, red)`.
		 *
		 * For a texture whose only content is coverage or a distance -- `Font`'s and `SdfFont`'s
		 * atlases -- where the three color channels would be a constant 255. The GL swizzle makes it
		 * sample exactly like the expanded RGBA version, so the shared shader's
		 * `v_Color * texture(...)` multiply still lands the stored value in alpha and takes its color
		 * from the vertex, for a quarter of the VRAM and a quarter of the `setData` upload. */
		Alpha,

		/** @brief Four 16-bit floating-point channels (`GL_RGBA16F`), for a render target that must
		 * hold values outside `[0, 1]` -- `LightLayer`'s light map, where a light brighter than 1 has
		 * to survive until it is multiplied onto the scene.
		 *
		 * Only meant as a `RenderTexture` attachment: `setData`/`setSubData` take 8-bit bytes, which
		 * would be misread as half floats, so they reject this format with a message on `std::cerr`. */
		RGBA16F
	};

	/**
	 * @brief Allocates an empty texture.
	 *
	 * @param width Texture width, in texels.
	 * @param height Texture height, in texels.
	 * @param format Pixel format; `Format::RGBA` unless the content is a single channel.
	 */
	Texture2D(uint32_t width, uint32_t height, Format format = Format::RGBA);

	/**
	 * @brief Loads a texture from an image file (PNG, JPEG, ...) via stb_image.
	 *
	 * Grayscale (1 channel) and grayscale+alpha (2 channels) images are swizzled so they sample like
	 * RGB(A) ones. On failure -- unreadable file, or an unsupported channel count -- an error is logged
	 * to `std::cerr` and the texture is left invalid (renderer id 0).
	 *
	 * @param path Path to the image file, UTF-8 encoded (also on Windows).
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
	 * On a mipmapped texture, the mip chain is regenerated from the new data, so this composes with
	 * `setMipmapped` in either order.
	 *
	 * @param data Pixel data, matching this texture's format and full width/height.
	 * @param size Data size, in bytes; must be exactly `getWidth() * getHeight() * bytes-per-texel`
	 * -- one byte per texel for `Format::Alpha`, four for `Format::RGBA`.
	 */
	void setData(const void* data, uint32_t size);

	/**
	 * @brief Replaces a sub-rectangle of this texture's pixel data.
	 *
	 * Unlike `setData`, which always re-uploads the whole texture, this touches only the given
	 * rectangle -- what `TextureAtlas` builds on to place each newly packed image with one small
	 * upload instead of re-uploading every texel already placed.
	 *
	 * On a mipmapped texture, the mip chain is regenerated from the texture's new data, same as
	 * `setData`.
	 *
	 * @param x Left edge of the sub-rectangle, in texels.
	 * @param y Top edge of the sub-rectangle, in texels.
	 * @param width Sub-rectangle width, in texels.
	 * @param height Sub-rectangle height, in texels.
	 * @param data Pixel data matching this texture's format, tightly packed, `width * height` texels.
	 * @param size Data size, in bytes; must be exactly `width * height * bytes-per-texel` -- one byte
	 * per texel for `Format::Alpha`, four for `Format::RGBA`.
	 */
	void setSubData(uint32_t x, uint32_t y, uint32_t width, uint32_t height, const void* data, uint32_t size);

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
	 * @brief Gets the rectangle covering this whole texture, in texels.
	 *
	 * What `Sprite` and `NinePatchSprite` reset their texture rect to when given a new texture.
	 *
	 * @return `IntRect(0, 0, getWidth(), getHeight())`.
	 */
	IntRect getBounds() const;

	/**
	 * @brief Gets this texture's pixel format.
	 *
	 * @return `Format::Alpha` for a single-channel texture, `Format::RGBA16F` for a floating-point
	 * one, `Format::RGBA` otherwise -- including
	 * every texture loaded from an image file, whatever its channel count, since those are swizzled
	 * to sample as RGB(A).
	 */
	Format getFormat() const;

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
	 * @brief Generates mip levels and switches to trilinear filtering when minified.
	 *
	 * Plain bilinear (`isSmooth() == true`) only ever samples the base level, so shrinking a texture
	 * well below its native size under-samples fine detail instead of properly averaging it away --
	 * visible as thin features (a distance field's thin strokes, `SdfFont`'s reason for calling this)
	 * coming out fainter or gap-toothed rather than cleanly softened. `true` regenerates the mip chain
	 * from this texture's *current* data and switches minification to `GL_LINEAR_MIPMAP_LINEAR`
	 * (or `GL_NEAREST_MIPMAP_NEAREST` if `!isSmooth()`); magnification is unaffected, since a mip
	 * chain only helps when shrinking. `false` leaves the generated levels in place but stops
	 * sampling them, reverting minification to plain `isSmooth()` filtering.
	 *
	 * Order relative to `setData` and `setSmooth` does not matter: `setData` regenerates the mip
	 * chain itself on an already-mipmapped texture, and `setSmooth` picks the mip-aware minification
	 * filter when this is set. A no-op if this texture failed to load.
	 *
	 * @param mipmapped `true` to generate and sample mip levels, `false` to stop sampling them.
	 */
	void setMipmapped(bool mipmapped);

	/**
	 * @brief Tells whether this texture samples mip levels when minified.
	 *
	 * @return `true` if mipmapped, `false` if not.
	 */
	bool isMipmapped() const;

	/**
	 * @brief Sets whether this texture wraps by repeating instead of clamping to its edge, along
	 * both axes.
	 *
	 * Textures clamp to their edge (`GL_CLAMP_TO_EDGE`) by default; tiling a texture across a mesh
	 * (e.g. a tilemap) needs `true` (`GL_REPEAT`) instead. A no-op if this texture failed to load.
	 * Equivalent to `setRepeat(repeat, repeat)`.
	 *
	 * @param repeat `true` to repeat, `false` to clamp to edge.
	 */
	void setRepeat(bool repeat);

	/**
	 * @brief Sets whether this texture wraps by repeating instead of clamping to its edge, per axis
	 * -- the `CanvasPattern::Repetition::RepeatX`/`RepeatY` case, which repeats along one axis while
	 * clamping the other. A no-op if this texture failed to load.
	 *
	 * @param repeatX `true` to repeat horizontally (`GL_TEXTURE_WRAP_S`), `false` to clamp.
	 * @param repeatY `true` to repeat vertically (`GL_TEXTURE_WRAP_T`), `false` to clamp.
	 */
	void setRepeat(bool repeatX, bool repeatY);

	/**
	 * @brief Tells whether this texture wraps by repeating instead of clamping to its edge, on both
	 * axes.
	 *
	 * @return `true` if repeating on both axes, `false` if either axis clamps to edge.
	 */
	bool isRepeated() const;

	/**
	 * @brief Tells whether this texture wraps by repeating instead of clamping to its edge, along
	 * its horizontal axis alone -- unlike `isRepeated()`, which only reports `true` when both axes
	 * repeat.
	 *
	 * @return `true` if repeating horizontally (`GL_TEXTURE_WRAP_S`), `false` if clamping.
	 */
	bool isRepeatedX() const;

	/**
	 * @brief Tells whether this texture wraps by repeating instead of clamping to its edge, along
	 * its vertical axis alone -- unlike `isRepeated()`, which only reports `true` when both axes
	 * repeat.
	 *
	 * @return `true` if repeating vertically (`GL_TEXTURE_WRAP_T`), `false` if clamping.
	 */
	bool isRepeatedY() const;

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
	Format format;
	std::string path;
	bool smooth;
	bool repeatedX;
	bool repeatedY;
	bool mipmapped = false;
	bool pixelsFlipped = false;
};

} /* namespace gl2d */

#endif /* TEXTURE_HPP_ */
