#ifndef TEXTUREATLAS_HPP_
#define TEXTUREATLAS_HPP_

#include "gl2d/ApiExport.hpp"

#include "gl2d/ImageData.hpp"
#include "gl2d/Rect.hpp"
#include "gl2d/Texture.hpp"

#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>

namespace gl2d {

/**
 * @brief Packs separately-authored images into one shared texture, at runtime.
 *
 * Where `SpriteSheet` cuts a single, already-authored image into a grid and/or named regions,
 * `TextureAtlas` builds that single image itself, out of pieces that started out as independent
 * files, `ImageData` buffers, or crops of yet another image (including an existing spritesheet) --
 * so sprites that would otherwise sit in several different textures can share one texture and one
 * `RenderWindow::MAX_TEXTURE_SLOTS` slot, letting the batcher merge far more draws into one draw
 * call. Every piece is placed by a simple shelf packer (left to right along the current row,
 * dropping to a fresh row when one no longer fits), the same strategy `GlyphShelfPacker` uses for
 * glyph atlases -- kept as a separate, smaller implementation here rather than shared with it, since
 * the two differ in both texel depth (four bytes per texel against one) and the coordinate space
 * they hand back (texel-space `IntRect`, for `Sprite::setTextureRect`, against normalized `Vec2`).
 *
 * The backing texture is allocated once, at construction, and explicitly cleared to fully
 * transparent -- `Texture2D`'s empty-allocating constructor otherwise leaves its initial content
 * driver-defined -- so any gap left between packed images (see `gap` below) reads as transparent
 * black rather than whatever the GPU happened to have there. Each `addImage` then uploads only the
 * rectangle it just placed, via `Texture2D::setSubData`, rather than re-uploading the whole atlas.
 *
 * As with `SpriteSheet` (see its own constructor doc), a `gap` of 0 lets adjacent images touch,
 * which bleeds a neighbor's edge texels into one drawn at a non-integer position or scale under
 * `Texture2D`'s default `GL_LINEAR` filtering; the default of 1 avoids it, and pixel art may still
 * prefer `getTexture()->setSmooth(false)` on top. A gap alone only trades the neighbor for
 * transparency, though: an image whose edges must stay opaque -- a terrain tile laid edge to edge
 * with others -- still fades into it, and a tiled map shows a faint seam around every tile. `extrude`
 * is the fix for that case: each image is packed surrounded by that many copies of its own border
 * texels, so filtering past its edge reads the image's own edge color instead. The rectangle
 * `getRegion` returns never includes the extruded border. There is no way to remove or replace a packed
 * image: adding a second one under a name already used simply repoints that name at the new
 * rectangle and leaves the first image's texels (now unreachable through this atlas) sitting in the
 * texture -- build a fresh atlas instead of trying to reuse one.
 */
class GL2D_API TextureAtlas {
public:
	/**
	 * @brief Allocates an empty, fully transparent square atlas.
	 *
	 * @param size Width and height of the backing texture, in texels.
	 * @param gap Empty texels left between two packed images, on both axes -- see the class
	 * documentation for why the default is not 0.
	 * @param extrude Texels of each image's border repeated around it, on every side, inside the space
	 * it is packed into (the `gap` then separates two extruded images) -- see the class documentation.
	 * 1 is enough for sprites drawn at or below twice their size without mipmapping.
	 */
	explicit TextureAtlas(uint32_t size, uint32_t gap = 1, uint32_t extrude = 0);

	/**
	 * @brief Loads a whole image file and packs it into the atlas.
	 *
	 * @param name Name the packed image is registered under; replaces any existing region with the
	 * same name (see the class documentation for what that does and doesn't do).
	 * @param path Path to the image file, UTF-8 encoded (also on Windows) -- see `Texture2D`'s own
	 * loading constructor for the encoding contract this shares.
	 * @return `true` if the image was loaded and packed, `false` if the file failed to load, is
	 * larger than the whole atlas, or no longer fits its remaining space -- logged to `std::cerr`
	 * either way, and the atlas is left unchanged.
	 */
	bool addImage(const std::string& name, const std::string& path);

	/**
	 * @brief Loads one sub-rectangle of an image file and packs just that crop into the atlas.
	 *
	 * Lets a handful of sprites be pulled out of an existing, larger sheet (a `SpriteSheet`-style
	 * asset, or another atlas entirely) and repacked into a smaller, purpose-built atlas alongside
	 * pieces from other sources -- without ever materializing a `Texture2D` for the source file.
	 *
	 * @param name Name the packed crop is registered under; replaces any existing region with the
	 * same name.
	 * @param path Path to the source image file, UTF-8 encoded (also on Windows).
	 * @param sourceRect Sub-rectangle to crop out of the source file, in that file's texel space.
	 * @return `true` if the crop was loaded and packed, `false` if the file failed to load,
	 * `sourceRect` doesn't lie fully within it, the crop is larger than the whole atlas, or no
	 * longer fits its remaining space -- logged to `std::cerr` either way.
	 */
	bool addImage(const std::string& name, const std::string& path, const IntRect& sourceRect);

	/**
	 * @brief Packs a CPU-side image buffer into the atlas.
	 *
	 * For a sprite built or edited at runtime (e.g. via `Canvas::getImageData`) rather than loaded
	 * from a file.
	 *
	 * @param name Name the packed image is registered under; replaces any existing region with the
	 * same name.
	 * @param image Image to pack; read immediately, so it need not outlive the call.
	 * @return `true` if the image was packed, `false` if it is larger than the whole atlas or no
	 * longer fits its remaining space -- logged to `std::cerr` either way.
	 */
	bool addImage(const std::string& name, const ImageData& image);

	/**
	 * @brief Gets the atlas's backing texture.
	 *
	 * @return The texture every packed image's rectangle is defined against -- what `Sprite::setTexture`
	 * takes, together with a rectangle from `getRegion`.
	 */
	const std::shared_ptr<Texture2D>& getTexture() const;

	/**
	 * @brief Looks up a packed image's rectangle.
	 *
	 * @param name Name given to `addImage`.
	 * @return The image's rectangle in the atlas texture's texel space, or `nullptr` if no image was
	 * packed under that name.
	 */
	const IntRect* getRegion(const std::string& name) const;

private:
	/**
	 * @brief Finds where the next `width` x `height` image should go, advancing the shelf packer's
	 * position as if it had already been placed there.
	 *
	 * Reserves room for the image's extruded border too.
	 *
	 * @param name Name being packed, for the error messages below.
	 * @param width Image width, in texels, without extrusion.
	 * @param height Image height, in texels, without extrusion.
	 * @param outRect Receives the image's own rectangle, extruded border excluded, on success only.
	 * @return `true` if a placement was found.
	 */
	bool place(const std::string& name, uint32_t width, uint32_t height, IntRect& outRect);

	/**
	 * @brief Places and uploads one RGBA image, and registers its name.
	 *
	 * @param name Name the packed image is registered under.
	 * @param rgba Tightly packed RGBA8 pixel data, `width * height * 4` bytes.
	 * @param width Image width, in texels.
	 * @param height Image height, in texels.
	 * @return `true` if the image was placed and uploaded.
	 */
	bool addPixels(const std::string& name, const uint8_t* rgba, uint32_t width, uint32_t height);

	std::shared_ptr<Texture2D> texture;
	uint32_t size;
	uint32_t gap;
	uint32_t extrude;
	uint32_t penX;
	uint32_t penY;
	uint32_t rowHeight;
	std::unordered_map<std::string, IntRect> regions;
};

} /* namespace gl2d */

#endif /* TEXTUREATLAS_HPP_ */
