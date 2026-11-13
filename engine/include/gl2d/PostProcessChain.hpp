#ifndef POSTPROCESSCHAIN_HPP_
#define POSTPROCESSCHAIN_HPP_

#include "gl2d/ApiExport.hpp"

#include "gl2d/Color.hpp"
#include "gl2d/PostProcessEffect.hpp"
#include "gl2d/RenderTexture.hpp"
#include "gl2d/View.hpp"

#include <cstdint>
#include <memory>
#include <vector>

namespace gl2d {

class RenderWindow;

/**
 * @brief A chain of full-screen post-processing effects rendered through ping-ponged render textures.
 *
 * Replaces `RenderWindow::clear`/`display` for a frame that goes through effects:
 * @code
 * gl2d::PostProcessChain chain(window, window.getWidth(), window.getHeight());
 * chain.addEffect(std::make_shared<gl2d::ShaderEffect>(BLUR_FRAGMENT_SOURCE));
 *
 * chain.clear(gl2d::Color::BLACK);   // instead of window.clear(...)
 * window.draw(everything);           // unchanged
 * chain.display();                   // runs every effect, then blits into the window
 * window.draw(hud);                  // drawn straight to the window, unprocessed
 * window.display();
 * @endcode
 *
 * Owns up to three `RenderTexture`s: one for the scene, always allocated (kept untouched, so a
 * compositing effect can read it -- see `ShaderEffect::setSceneInput`) and two ping-ponged between
 * effects, allocated lazily on the first `addEffect` -- a chain with no effect only ever costs the
 * scene target. Like every `RenderTexture`, they belong to the window's GL context: declare a chain
 * *after* the `RenderWindow` it draws into, so it is destroyed first.
 *
 * A scissor rectangle set on `window` (`RenderWindow::setScissor`) applies to the scene drawn between
 * `clear()` and `display()`, like any other draw into the scene target. `display()` suspends it for
 * the effect passes and the final blit -- an effect works on whole images, and a rectangle meant for
 * the scene has no meaning against a ping-pong target -- and restores it afterwards, for whatever is
 * drawn on top. An exact-shape `Canvas::clip()` left active on the scene is likewise confined to the
 * scene target (see `RenderWindow::endClipMaskBuild`).
 */
class GL2D_API PostProcessChain {
public:
	/**
	 * @brief Allocates the scene target at the given size.
	 *
	 * @param window Window this chain draws into; must outlive the chain.
	 * @param width Width of every target this chain owns, in texels.
	 * @param height Height of every target this chain owns, in texels.
	 */
	PostProcessChain(RenderWindow& window, uint32_t width, uint32_t height);

	PostProcessChain(const PostProcessChain&) = delete;
	PostProcessChain& operator=(const PostProcessChain&) = delete;

	/**
	 * @brief Tells whether this chain's scene target was created successfully.
	 *
	 * @return `true` if this chain can be cleared/drawn into/displayed.
	 */
	bool isValid() const;

	/**
	 * @brief Appends an effect; effects run in insertion order.
	 *
	 * @param effect Effect to append; a null or invalid effect is simply skipped when the chain runs.
	 */
	void addEffect(const std::shared_ptr<PostProcessEffect>& effect);

	/** @brief Removes every effect; the chain then behaves like one with none. */
	void clearEffects();

	/**
	 * @brief Recreates the targets at a new size, e.g. after `Event::Resized`.
	 *
	 * A chain whose size no longer matches the window still displays correctly, but through a
	 * bilinear rescale of the final blit -- i.e. blurry. A no-op if the size is unchanged.
	 *
	 * A camera set via `setView` survives the resize; a chain that never had `setView` called on it
	 * keeps rendering through a view matching the new size, same as before.
	 *
	 * @param width New width, in texels.
	 * @param height New height, in texels.
	 */
	void resize(uint32_t width, uint32_t height);

	/**
	 * @brief Clears the scene target and redirects subsequent `window.draw` calls into it.
	 *
	 * @param color Color the scene target is cleared to.
	 */
	void clear(const Color& color = Color::BLACK);

	/**
	 * @brief Runs every effect in order, then draws the result into the window.
	 *
	 * Restores the window's active view and scissor rectangle afterwards (both are suspended while the
	 * effects and the blit run); does not present -- call `window.display()` as usual, after any
	 * unprocessed overlay (HUD, debug text) you want on top.
	 */
	void display();

	/**
	 * @brief Sets the view the scene is drawn through, the counterpart of `RenderWindow::setView`.
	 *
	 * Without this, the scene would always render through the scene target's own default view,
	 * ignoring any camera the caller set on `window` -- a `RenderTexture`'s view is independent from
	 * the window's, see `RenderWindow::setView(RenderTexture&, const View&)`.
	 *
	 * @param view View to render the scene through.
	 */
	void setView(const View& view);

	/**
	 * @brief Gets the view the scene is currently drawn through.
	 *
	 * @return The current scene view.
	 */
	const View& getView() const;

	/**
	 * @brief Gets the view matching the scene target's own pixel dimensions.
	 *
	 * @return The target-sized view.
	 */
	const View& getDefaultView() const;

	/**
	 * @brief The final result of the last `display()` call, also usable as an ordinary texture (e.g.
	 * for a `Sprite`).
	 *
	 * @return The chain's output texture: the scene's, unmodified, if it has no valid effect. Can be
	 * an empty `shared_ptr` if the last `resize()` failed to allocate its target (e.g. a `0x0` resize
	 * from a minimized window) -- check `isValid()`, or the returned pointer, before dereferencing.
	 */
	const std::shared_ptr<Texture2D>& getResult() const;

	/**
	 * @brief Gets this chain's current width.
	 *
	 * @return Width, in texels.
	 */
	uint32_t getWidth() const;

	/**
	 * @brief Gets this chain's current height.
	 *
	 * @return Height, in texels.
	 */
	uint32_t getHeight() const;

private:
	/**
	 * @brief Allocates the ping-pong target pair, unless they already exist.
	 */
	void ensurePingPongTargets();

	RenderWindow& window;
	uint32_t width;
	uint32_t height;

	std::unique_ptr<RenderTexture> sceneTarget;
	std::unique_ptr<RenderTexture> pingPongTargets[2];

	/* The chain's most recent output: sceneTarget's texture until the first display() call, then
	 * whichever target (scene, if no valid effect ran, or the last ping-pong target written to)
	 * display() last wrote into. */
	std::shared_ptr<Texture2D> result;

	std::vector<std::shared_ptr<PostProcessEffect>> effects;
};

} /* namespace gl2d */

#endif /* POSTPROCESSCHAIN_HPP_ */
