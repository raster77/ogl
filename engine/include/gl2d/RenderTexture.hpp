#ifndef RENDERTEXTURE_HPP_
#define RENDERTEXTURE_HPP_

#include "gl2d/ApiExport.hpp"

#include "gl2d/Texture.hpp"
#include "gl2d/View.hpp"

#include <cstdint>
#include <memory>

namespace gl2d {

class RenderWindow;

/**
 * @brief An offscreen render target backed by a framebuffer object and a color texture.
 *
 * The building block for render-to-texture effects (post-processing, reflections, shadow maps,
 * minimaps): `RenderWindow::clear`/`draw`/`display` can target a `RenderTexture` instead of the
 * window's own framebuffer, using the exact same shared shader and batching pipeline, and the
 * result is available afterwards as an ordinary `Texture2D` via `getTexture()` -- usable by a
 * `Sprite` like any other texture.
 *
 * Like `Texture2D` and `Shader`, this assumes an OpenGL context is already current (i.e. a
 * `RenderWindow` has already been created) when it is constructed, and belongs to that context:
 * destroy every `RenderTexture` before the `RenderWindow` that owns the context -- declaring it
 * after the window is enough, since destruction runs in reverse order.
 *
 * Carries a combined depth/stencil renderbuffer attachment alongside its color texture. Unused for
 * depth -- this engine keeps `GL_DEPTH_TEST` off throughout (see `RenderWindow`), so draw order
 * stays drawing order, both on screen and into a `RenderTexture` -- but read and written by
 * `Canvas::clip()`'s exact-shape clip mask (`RenderWindow::beginClipMaskBuild`/`addClipMaskLayer`/
 * `endClipMaskBuild`), the one feature in this engine that needs a stencil buffer, and needs one on
 * whichever render target a `Canvas` is currently drawing into, this one included.
 *
 * Its default view Y-flips its projection like every other `gl2d` view (world `y = 0` maps to the
 * *top* of the target), which makes texel row 0 of the underlying color texture the *bottom* row of
 * whatever was rendered -- the opposite of a `Texture2D` loaded from a file, where row 0 is the top.
 * `getTexture()` marks this on the returned `Texture2D` (see `Texture2D::arePixelsFlipped`), and
 * `RenderWindow::drawQuad` reads it so a `Sprite` samples a render texture right-side up regardless
 * of which kind of texture it holds.
 */
class GL2D_API RenderTexture {
public:
	/**
	 * @brief Allocates the framebuffer and its color texture attachment.
	 *
	 * On failure -- framebuffer incompletion, or the underlying `Texture2D` failing to allocate --
	 * an error is logged to `std::cerr` and the object is left invalid; check `isValid()` before
	 * use.
	 *
	 * @param width Width, in texels.
	 * @param height Height, in texels.
	 * @param format Pixel format of the color texture; `Format::RGBA16F` for a target that must hold
	 * values above 1 (and then stays valid only if the driver can render to it, else invalid).
	 * @param withStencil Whether to attach a depth/stencil renderbuffer (4 bytes per texel). Only
	 * `Canvas::clip()`'s exact-shape clip mask needs one; an intermediate target that only ever
	 * receives full-screen passes (blur, bloom, light maps) can pass `false` to save that memory.
	 * Clearing such a target is still fine; building a clip mask on it is not supported.
	 */
	RenderTexture(uint32_t width, uint32_t height, Texture2D::Format format = Texture2D::Format::RGBA,
			bool withStencil = true);

	/**
	 * @brief Deletes the underlying framebuffer object; the color texture and depth/stencil
	 * renderbuffer are released with it.
	 *
	 * If this target is the one its `RenderWindow` is currently drawing into, the window is first
	 * switched back to its own framebuffer (flushing whatever is pending into this target), so it
	 * never keeps a dangling pointer to this object's view or a stale framebuffer id. The GL calls
	 * run against the window's context, made current for the occasion; if that window is already
	 * gone, its context took the GL objects with it and nothing is deleted.
	 */
	~RenderTexture();

	RenderTexture(const RenderTexture&) = delete;
	RenderTexture& operator=(const RenderTexture&) = delete;

	/**
	 * @brief Tells whether the framebuffer was created successfully.
	 *
	 * @return `true` if this render texture can be drawn into, `false` otherwise.
	 */
	bool isValid() const;

	/**
	 * @brief Gets this render texture's width.
	 *
	 * @return Width, in texels.
	 */
	uint32_t getWidth() const;

	/**
	 * @brief Gets this render texture's height.
	 *
	 * @return Height, in texels.
	 */
	uint32_t getHeight() const;

	/**
	 * @brief Gets the color texture rendered into, for sampling elsewhere (e.g. via `Sprite`).
	 *
	 * @return The color attachment.
	 */
	const std::shared_ptr<Texture2D>& getTexture() const;

	/**
	 * @brief Gets the underlying OpenGL framebuffer object id.
	 *
	 * @return The renderer id, or 0 if this render texture is invalid.
	 */
	uint32_t getRendererId() const;

	/**
	 * @brief Gets the view currently used to render into this target.
	 *
	 * @return The current view; see `RenderWindow::setView(RenderTexture&, const View&)`.
	 */
	const View& getView() const;

	/**
	 * @brief Gets the view matching this render texture's own pixel dimensions.
	 *
	 * @return The texture-sized view.
	 */
	const View& getDefaultView() const;

private:
	/* Lets RenderWindow::setView(RenderTexture&, const View&) write `view` directly, after
	 * flushing any batch pending under the old one -- the same reasoning as its window-targeted
	 * overload. The same pattern Drawable uses to let only RenderWindow call its protected draw. */
	friend class RenderWindow;

	/* The window whose context was current at construction, i.e. the one the GL objects belong to.
	 * Never dereferenced without RenderWindow::findLiveWindow, since the window may be destroyed first. */
	RenderWindow* owner;
	uint32_t rendererId;
	uint32_t depthStencilRenderbuffer;
	uint32_t width;
	uint32_t height;
	std::shared_ptr<Texture2D> texture;
	View view;
	View defaultView;
};

} /* namespace gl2d */

#endif /* RENDERTEXTURE_HPP_ */
