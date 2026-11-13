#ifndef POSTPROCESSEFFECT_HPP_
#define POSTPROCESSEFFECT_HPP_

#include "gl2d/ApiExport.hpp"

#include <memory>

namespace gl2d {

struct PostProcessContext;
class RenderTexture;
class RenderWindow;
class Texture2D;

/**
 * @brief One post-processing effect: reads a source texture, writes a destination render texture.
 *
 * The interface `PostProcessChain` runs. An effect is free to be more than one pass -- it receives
 * the `RenderWindow` (through `PostProcessContext`) and can clear/draw/display as many intermediate
 * targets of its own as it needs (a separable blur is two, a bloom is four) -- as long as its final
 * write lands in `PostProcessContext::destination`.
 *
 * That last part is a hard requirement, not a convention: a chain commits to an effect the moment
 * `isValid()` says yes, and calls `RenderWindow::display(destination)` straight after `apply`
 * returns -- which asserts the destination is the active render target, and in a release build
 * leaves the destination holding the *previous* frame's ping-pong contents if the effect wrote
 * nothing, feeding that on to the rest of the chain. An effect that discovers mid-`apply` that it
 * cannot run (a lazily allocated intermediate target that failed, say) must therefore still write
 * something; `blitPassthrough` is the fallback for exactly that, making the failure equivalent to
 * the chain having skipped the effect outright.
 *
 * `apply` is `protected` with `PostProcessChain` as a `friend`, so only a chain can run an effect --
 * the same access pattern `Drawable` uses with `RenderWindow`.
 */
class GL2D_API PostProcessEffect {
public:
	virtual ~PostProcessEffect() = default;

	/**
	 * @brief Tells whether this effect is ready to run (e.g. its shader compiled).
	 *
	 * An invalid effect is skipped by the chain rather than breaking the frame, the same way an
	 * invalid custom shader falls back to the default one in `RenderWindow::drawQuad`.
	 *
	 * @return `true` if this effect can be applied.
	 */
	virtual bool isValid() const = 0;

protected:
	friend class PostProcessChain;

	/**
	 * @brief Runs this effect, writing the result into `context.destination`.
	 *
	 * @param context Window, source texture, untouched scene texture and destination for this pass.
	 */
	virtual void apply(const PostProcessContext& context) = 0;

	/**
	 * @brief Copies `source` into `destination` unchanged, as the fallback when a pass cannot run.
	 *
	 * The way an effect honours the "always write the destination" requirement documented on this
	 * class when it has to give up mid-`apply`: the chain then carries on with the un-effected image
	 * rather than with whatever the ping-pong target happened to hold, which is what
	 * `PostProcessEffect::isValid` returning `false` would have produced.
	 *
	 * Like every other pass, this draws in `BlendMode::NONE`, so it overwrites the destination
	 * outright and needs no clear. Unlike the shader-carrying passes it takes `RenderWindow`'s
	 * *batched* path (no custom shader means nothing defers), so it is only on screen once something
	 * flushes -- `PostProcessChain::display` always does, but a caller driving an effect by hand must
	 * flush the window itself, exactly as it must for any other draw.
	 *
	 * A destination that is not valid makes this a no-op: there is nowhere safe to put the pixels,
	 * and drawing anyway would push them into whichever target is currently bound.
	 *
	 * @param window Window to draw the copy through.
	 * @param source Texture to copy; an empty or invalid pointer writes the engine's white texture,
	 * matching every other draw path's fallback.
	 * @param destination Render texture the copy is written into.
	 */
	static void blitPassthrough(RenderWindow& window, const std::shared_ptr<Texture2D>& source,
			RenderTexture& destination);
};

} /* namespace gl2d */

#endif /* POSTPROCESSEFFECT_HPP_ */
