#ifndef BLUREFFECT_HPP_
#define BLUREFFECT_HPP_

#include "gl2d/ApiExport.hpp"

#include "gl2d/PostProcessEffect.hpp"
#include "gl2d/RenderTexture.hpp"
#include "gl2d/Shader.hpp"

#include <cstdint>
#include <memory>

namespace gl2d {

class RenderWindow;
class Texture2D;

/**
 * @brief A two-pass separable blur, over a 17-tap bell-shaped kernel.
 *
 * The first `PostProcessEffect` with more than one internal pass: a horizontal blur into
 * an intermediate `RenderTexture` this effect owns, then a vertical blur from there into
 * the destination -- the same construction `examples/postprocess/Main.cpp` used to prove
 * out by hand (`NEON_BLUR_HORIZONTAL/VERTICAL_FRAGMENT_SOURCE`) before this class existed.
 * Both passes run the same shader, told which way to walk through a `u_Direction` uniform.
 *
 * Separability is what makes the two passes worth the intermediate target: 17 taps each,
 * so 34 in total, against the 17² = 289 a single combined 2D kernel would need to cover
 * the same footprint. The tap count is fixed; `radius` spreads those taps further apart
 * rather than adding more of them, so widening the blur costs nothing extra (see
 * `setRadius`).
 *
 * The kernel is not gaussian -- tap `i` is weighted `1 / (1 + 0.15 · i²)`, a Lorentzian,
 * which has heavier tails than a gaussian of a similar width and so spreads a highlight
 * further for the same tap count. That is the shape the neon-glow look in
 * `examples/postprocess/Main.cpp` was tuned against, and what `BloomEffect` inherits.
 *
 * `apply()` (run only by a `PostProcessChain`, per `PostProcessEffect`) is a one-line
 * delegation to `run()`, which is public: `PostProcessEffect::apply`'s `protected` access
 * with only `PostProcessChain` as a `friend` means a *different* effect that owns a
 * `BlurEffect` (`BloomEffect`, or any future compositing effect) cannot call `apply()` on
 * it -- C++'s protected-access rule only grants that through an object of the caller's own
 * type, and `BloomEffect` is not a `BlurEffect`. `run()` is the same two passes, exposed
 * without that restriction, so both a chain (`chain.addEffect(blur)`) and another effect
 * or plain user code (`blur.run(window, source, destination)`) can drive it.
 */
class GL2D_API BlurEffect : public PostProcessEffect {
public:
	/**
	 * @brief Builds the two blur passes.
	 *
	 * @param radius Tap spacing in texels; see `setRadius`.
	 */
	explicit BlurEffect(float radius = 3.0f);

	/**
	 * @brief Sets how far apart, in texels, the blur samples its 17 taps per pass.
	 *
	 * A bigger radius spreads the same fixed tap count further, for a wider (but coarser)
	 * blur, without recompiling the shader. The reach either side of a pixel is therefore
	 * `8 · radius` texels *of the texture being sampled*, which is worth remembering when
	 * the blur runs on a downscaled target (as it does inside `BloomEffect`): the on-screen
	 * reach is that many texels multiplied by the downscale factor.
	 *
	 * @param radius Tap spacing, in texels.
	 */
	void setRadius(float radius);

	/**
	 * @brief Gets the current tap spacing.
	 *
	 * @return Tap spacing, in texels.
	 */
	float getRadius() const;

	/**
	 * @brief Runs the horizontal-then-vertical blur directly, without a `PostProcessChain`.
	 *
	 * See this class's documentation for why this exists alongside the protected `apply`.
	 *
	 * Passing the same render texture as both `source` and `destination` is legal: the
	 * horizontal pass has finished reading the source by the time the vertical pass writes
	 * it back, so no pass ever samples the target it is drawing into. `BloomEffect` relies
	 * on this to blur its bright-pass target in place.
	 *
	 * @param window Window to draw the two passes through.
	 * @param source Texture to blur.
	 * @param destination Render texture the blurred result is written into.
	 */
	void run(RenderWindow& window, const std::shared_ptr<Texture2D>& source, RenderTexture& destination);

	bool isValid() const override;

protected:
	void apply(const PostProcessContext& context) override;

private:
	/**
	 * @brief Allocates (or reallocates, on a size or format change) the horizontal pass's output
	 * target.
	 *
	 * The format follows the destination's, so a floating-point destination (`LightLayer`'s
	 * RGBA16F scratch) is not clamped to `[0, 1]` and quantized to 8 bits between the two passes.
	 *
	 * @param width Width the target must match, in texels.
	 * @param height Height the target must match, in texels.
	 * @param format Pixel format the target must match.
	 */
	void ensureIntermediateTarget(uint32_t width, uint32_t height, Texture2D::Format format);

	/* One shader for both passes, walked along u_Direction: the two differ by nothing else, and
	 * a second copy of the kernel is a second place to keep the weights in step. */
	std::shared_ptr<Shader> blurShader;

	/* Holds the horizontal pass's output; sized lazily against whatever destination run()
	 * is first given, and reallocated if a later call passes a different size (e.g. after a
	 * PostProcessChain::resize) -- the same lazy-sizing PostProcessChain itself uses for its
	 * ping-pong targets. That reallocation is silent and unconditional, so one shared effect
	 * instance driven by two differently sized chains rebuilds this target on every run:
	 * give each chain its own BlurEffect instead. */
	std::unique_ptr<RenderTexture> intermediateTarget;

	float radius;

	/* Reported once rather than every frame, the same way Shader's missing-uniform diagnostic is:
	 * an allocation that failed once fails identically on every following frame. */
	bool targetFailureReported;
};

} /* namespace gl2d */

#endif /* BLUREFFECT_HPP_ */
