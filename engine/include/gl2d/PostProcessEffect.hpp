#ifndef POSTPROCESSEFFECT_HPP_
#define POSTPROCESSEFFECT_HPP_

namespace gl2d {

struct PostProcessContext;

/**
 * @brief One post-processing effect: reads a source texture, writes a destination render texture.
 *
 * The interface `PostProcessChain` runs. An effect is free to be more than one pass -- it receives
 * the `RenderWindow` (through `PostProcessContext`) and can clear/draw/display as many intermediate
 * targets of its own as it needs (a separable gaussian blur is two, a bloom is four) -- as long as
 * its final write lands in `PostProcessContext::destination`.
 *
 * `apply` is `protected` with `PostProcessChain` as a `friend`, so only a chain can run an effect --
 * the same access pattern `Drawable` uses with `RenderWindow`.
 */
class PostProcessEffect {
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
};

} /* namespace gl2d */

#endif /* POSTPROCESSEFFECT_HPP_ */
