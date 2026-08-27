#ifndef POSTPROCESSCONTEXT_HPP_
#define POSTPROCESSCONTEXT_HPP_

#include <memory>

namespace gl2d {

class RenderWindow;
class RenderTexture;
class Texture2D;

/**
 * @brief Everything one post-processing pass needs, as run by `PostProcessChain`.
 *
 * Passed as one `struct` rather than four parameters, in the style of `RenderStates`: a field added
 * later (a time value, a frame index, a shared scratch target) then doesn't require rewriting every
 * `PostProcessEffect` override already written against this contract.
 */
struct PostProcessContext {
	/** @brief Window owning the GL context; an effect draws its full-screen quad through it. */
	RenderWindow& window;

	/**
	 * @brief Texture this pass reads: the previous pass's output, or the scene for the first pass.
	 *
	 * Always a `RenderTexture`'s color attachment, so `v_TexCoord.y` grows *upward* on screen -- see
	 * `ShaderEffect` for the full pass contract.
	 */
	std::shared_ptr<Texture2D> source;

	/**
	 * @brief The untouched scene, as drawn before any effect ran.
	 *
	 * What a compositing pass (bloom, glow) needs alongside `source`: the chain keeps the scene in a
	 * target of its own rather than ping-ponging over it. Re-read from the context every frame, so a
	 * `PostProcessChain::resize` that recreates the targets can't leave an effect holding a dead
	 * texture.
	 */
	std::shared_ptr<Texture2D> scene;

	/** @brief Render texture this pass must write its result into. */
	RenderTexture& destination;
};

} /* namespace gl2d */

#endif /* POSTPROCESSCONTEXT_HPP_ */
