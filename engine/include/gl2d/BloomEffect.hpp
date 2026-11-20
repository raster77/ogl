#ifndef BLOOMEFFECT_HPP_
#define BLOOMEFFECT_HPP_

#include "gl2d/ApiExport.hpp"

#include "gl2d/BlurEffect.hpp"
#include "gl2d/PostProcessEffect.hpp"
#include "gl2d/RenderTexture.hpp"
#include "gl2d/Shader.hpp"

#include <cstdint>
#include <memory>

namespace gl2d {

class RenderWindow;
class Texture2D;

/**
 * @brief Neon-glow bloom: bright-pass, blur, additive composite against the untouched scene.
 *
 * Four passes in total -- bright-pass, the two `BlurEffect` owns internally, then this
 * class's own composite -- the same construction `examples/postprocess/Main.cpp` proved out
 * by hand (`NEON_BRIGHT_PASS/COMPOSITE_FRAGMENT_SOURCE` plus a `BlurEffect`-shaped pair of
 * blur passes) before this class existed, parametrized (`setThreshold`/`setIntensity`
 * instead of the example's hardcoded `smoothstep(0.35, 0.75, ...)` / `x 1.6`).
 *
 * In a chain, the composite adds the glow to the effect's own source (the previous effect's
 * output) unless `setCompositeOnScene(true)` selects the chain's untouched scene instead.
 * `run()` takes its scene explicitly.
 *
 * The bright-pass and the blur run on a target downscaled by `getDownscale()` (2 by default),
 * and only the final composite is full resolution -- the conventional arrangement for bloom,
 * and close to free in quality terms since the glow is about to be blurred anyway. It costs a
 * quarter of the fill rate and a quarter of the VRAM of the full-resolution version, and looks
 * the same: `setBlurRadius` is expressed in destination texels and divided by the downscale on
 * its way to the blur, so the glow's on-screen reach does not move with it.
 *
 * `apply()` is a one-line delegation to the public `run()`, for the same reason
 * `BlurEffect` has both: `PostProcessEffect::apply`'s `protected` access, `friend`ed only to
 * `PostProcessChain`, would otherwise make it impossible for this class's own `apply()` to
 * even call its *own* base signature meaningfully outside a chain -- and `run()` is what a
 * caller uses to bloom a texture directly, or what a future effect composing `BloomEffect`
 * the way this class composes `BlurEffect` would call.
 */
class GL2D_API BloomEffect : public PostProcessEffect {
public:
	/**
	 * @brief Builds the bright-pass, blur and composite shaders.
	 *
	 * @param threshold Brightness above which a pixel starts contributing to the glow; see `setThreshold`.
	 * @param intensity Multiplier applied to the blurred glow before it is added to the scene; see `setIntensity`.
	 */
	explicit BloomEffect(float threshold = 0.35f, float intensity = 1.6f);

	/**
	 * @brief Sets the brightness threshold the bright-pass keeps.
	 *
	 * A pixel's brightness is `max(r, g, b)`; the bright-pass ramps from fully rejected at
	 * `threshold` to fully kept at `threshold + 0.4` (`smoothstep`), so lowering this widens
	 * how much of the scene glows.
	 *
	 * @param threshold Brightness threshold, typically in `[0, 1]`.
	 */
	void setThreshold(float threshold);

	/**
	 * @brief Gets the current brightness threshold.
	 *
	 * @return Brightness threshold.
	 */
	float getThreshold() const;

	/**
	 * @brief Sets how strongly the blurred glow is added back onto the scene.
	 *
	 * @param intensity Multiplier applied to the glow before the additive composite.
	 */
	void setIntensity(float intensity);

	/**
	 * @brief Gets the current glow intensity.
	 *
	 * @return Glow intensity multiplier.
	 */
	float getIntensity() const;

	/**
	 * @brief Sets the tap spacing of the internal `BlurEffect`, i.e. how wide the glow spreads.
	 *
	 * Expressed in *destination* texels, not in texels of the downscaled target the blur actually
	 * runs on: this class divides by `getDownscale()` on the way in, so a given radius spreads the
	 * glow just as far on screen whatever the downscale is set to. The reach either side of a
	 * pixel is `8 · radius` destination texels (`BlurEffect` spreads 17 taps, 8 each way).
	 *
	 * @param radius Tap spacing, in destination texels; see `BlurEffect::setRadius`.
	 */
	void setBlurRadius(float radius);

	/**
	 * @brief Gets the current glow spread.
	 *
	 * @return Tap spacing, in destination texels.
	 */
	float getBlurRadius() const;

	/**
	 * @brief Sets how far the bright-pass and blur targets are downscaled from the destination.
	 *
	 * 1 runs the whole effect at full resolution; 2 (the default) at half in each dimension, for
	 * a quarter of the fill rate and VRAM; 4 at a quarter. Higher values are progressively
	 * cheaper and progressively blockier at the point where the glow is upscaled back onto the
	 * scene, though a blurred glow tolerates far more of that than a sharp image would.
	 *
	 * Above 2, small highlights may flicker under motion. The bright-pass downsamples with nothing
	 * but the texture unit's bilinear filtering, which averages the 2x2 texels nearest each glow
	 * texel's center: that covers every source texel at 2, but at 3 and above it skips some, so a
	 * bright element a texel or two wide can land between samples and vanish from the glow, then
	 * reappear as it moves a sub-pixel further. Large or soft light sources are unaffected.
	 *
	 * Changing this re-allocates the glow target on the next run. It does *not* change how wide
	 * the glow looks: `setBlurRadius` is expressed in destination texels and divided by this
	 * factor on the way to the blur.
	 *
	 * @param downscale Divisor applied to the destination's dimensions; 0 is treated as 1.
	 */
	void setDownscale(uint32_t downscale);

	/**
	 * @brief Gets the current downscale factor of the bright-pass and blur targets.
	 *
	 * @return The divisor applied to the destination's dimensions.
	 */
	uint32_t getDownscale() const;

	/**
	 * @brief Chooses what the glow is added onto when this effect runs inside a `PostProcessChain`.
	 *
	 * By default (`false`) the glow lands on the effect's own source, i.e. the output of the previous
	 * effect, so an effect placed before the bloom (lighting, a color grade) stays visible. With
	 * `true` it lands on `PostProcessContext::scene`, the raw scene before any effect, which drops
	 * the previous effects from the base image and keeps only their reflection in the glow.
	 * Has no effect on `run()`, which takes its scene explicitly.
	 *
	 * @param compositeOnScene True to compose onto the chain's raw scene instead of the source.
	 */
	void setCompositeOnScene(bool compositeOnScene);

	/**
	 * @brief Tells whether the chain's raw scene is used as the composite base.
	 *
	 * @return True if composing onto `PostProcessContext::scene`, false for the source.
	 */
	bool isCompositeOnScene() const;

	/**
	 * @brief Runs bright-pass, blur and composite directly, without a `PostProcessChain`.
	 *
	 * See this class's documentation for why this exists alongside the protected `apply`.
	 *
	 * `source` and `scene` may each be any texture, a `RenderTexture`'s or one loaded from a file,
	 * and need not match: each one's `Texture2D::arePixelsFlipped` is honored on its own, so the
	 * glow and the scene it lands on stay aligned and upright either way.
	 *
	 * @param window Window to draw the passes through.
	 * @param source Texture the bright-pass reads.
	 * @param scene Untouched scene the glow is additively composited onto; an empty pointer
	 * writes the bare glow (`glow · intensity`, fully opaque) instead, rather than compositing
	 * against anything.
	 * @param destination Render texture the composited result is written into.
	 */
	void run(RenderWindow& window, const std::shared_ptr<Texture2D>& source,
			const std::shared_ptr<Texture2D>& scene, RenderTexture& destination);

	bool isValid() const override;

protected:
	void apply(const PostProcessContext& context) override;

private:
	/**
	 * @brief Allocates (or reallocates, on a size change) the glow target.
	 *
	 * @param width Width the target must match, in texels.
	 * @param height Height the target must match, in texels.
	 */
	void ensureGlowTarget(uint32_t width, uint32_t height);

	std::shared_ptr<Shader> brightPassShader;
	std::shared_ptr<Shader> compositeShader;
	BlurEffect blur;

	/* One target, not two: the bright-pass writes it, then the blur reads it and writes it back in
	 * place (legal -- see BlurEffect::run), so a separate "blurred glow" target would only ever hold
	 * a copy of this one. Sized to the destination divided by `downscale`, and reallocated silently
	 * whenever that size changes, with the same caveat BlurEffect's intermediate target carries: one
	 * shared instance driven by two differently sized chains rebuilds it every run. */
	std::unique_ptr<RenderTexture> glowTarget;

	float threshold;
	float intensity;

	/* Kept here rather than read back from `blur` because it is stored in *destination* texels:
	 * run() divides it by `downscale` before handing it over, so the on-screen glow width stays
	 * put when the downscale changes. */
	float blurRadius;

	uint32_t downscale;

	bool compositeOnScene;

	/* Reported once rather than every frame; see BlurEffect for the same flag and reasoning. */
	bool targetFailureReported;
};

} /* namespace gl2d */

#endif /* BLOOMEFFECT_HPP_ */
