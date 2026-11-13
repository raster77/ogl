#ifndef GLOWEFFECT_HPP_
#define GLOWEFFECT_HPP_

#include "gl2d/ApiExport.hpp"

#include "gl2d/BlurEffect.hpp"
#include "gl2d/Color.hpp"
#include "gl2d/PostProcessEffect.hpp"
#include "gl2d/RenderTexture.hpp"
#include "gl2d/Shader.hpp"

#include <cstdint>
#include <memory>

namespace gl2d {

class RenderWindow;
class Texture2D;

/**
 * @brief Neon-halo effect: a tinted, blurred copy of the source's silhouette, added back
 * on top of it.
 *
 * `DropShadowEffect`'s sibling, built from the same three-stage shape `BloomEffect` uses
 * (tint/blur/composite): a tint pass recolors the whole source's *alpha* to `glowColor`
 * (no offset -- a halo is centered on its source, unlike a shadow), the two passes
 * `BlurEffect` owns internally spread it, and this class's own composite adds it back
 * additively rather than compositing it behind the source the way `DropShadowEffect`
 * does. That is also what tells the two classes apart from `BloomEffect`: `BloomEffect`
 * decides what glows by brightness threshold against a full scene, while this class (like
 * `DropShadowEffect`) derives its silhouette from a single source's alpha channel, exactly
 * the shape a single glowing sprite or a piece of glowing text needs -- see
 * `examples/glow/Main.cpp`, which renders exactly that (nothing else) into an offscreen
 * layer before running it through this effect, the same split
 * `examples/dropshadow/Main.cpp` uses.
 *
 * `apply()` is a one-line delegation to the public `run()`, for the same reason
 * `BlurEffect`, `BloomEffect` and `DropShadowEffect` all have one:
 * `PostProcessEffect::apply`'s `protected` access, `friend`ed only to `PostProcessChain`,
 * would otherwise make it impossible to drive this effect directly or for a future
 * compositing effect that owns a `GlowEffect` to run it.
 */
class GL2D_API GlowEffect : public PostProcessEffect {
public:
	/**
	 * @brief Builds the tint and composite shaders, and the internal blur pass.
	 *
	 * @param blurRadius Tap spacing of the internal blur, in texels; see `setBlurRadius`.
	 * @param glowColor Tint of the halo; see `setGlowColor`.
	 * @param intensity Multiplier applied to the blurred halo before it is added back; see `setIntensity`.
	 */
	explicit GlowEffect(float blurRadius = 6.0f, Color glowColor = Color::WHITE, float intensity = 1.5f);

	/**
	 * @brief Sets the tap spacing of the internal `BlurEffect`, i.e. how wide the halo spreads.
	 *
	 * @param radius Tap spacing, in texels; see `BlurEffect::setRadius`.
	 */
	void setBlurRadius(float radius);

	/**
	 * @brief Gets the current halo spread.
	 *
	 * @return Tap spacing, in texels.
	 */
	float getBlurRadius() const;

	/**
	 * @brief Sets the halo's tint.
	 *
	 * The alpha channel scales the source's own alpha at every pixel, so a half-transparent
	 * source casts a proportionally fainter halo rather than a flat, uniformly-opaque one.
	 *
	 * @param color Halo tint; typically a saturated color for a "neon" look.
	 */
	void setGlowColor(const Color& color);

	/**
	 * @brief Gets the current halo tint.
	 *
	 * @return Halo tint.
	 */
	const Color& getGlowColor() const;

	/**
	 * @brief Sets how strongly the blurred halo is added back onto the source.
	 *
	 * @param intensity Multiplier applied to the halo before the additive composite.
	 */
	void setIntensity(float intensity);

	/**
	 * @brief Gets the current halo intensity.
	 *
	 * @return Halo intensity multiplier.
	 */
	float getIntensity() const;

	/**
	 * @brief Runs the tint, blur and composite passes directly, without a `PostProcessChain`.
	 *
	 * See this class's documentation for why this exists alongside the protected `apply`.
	 *
	 * `source` may be any texture, a `RenderTexture`'s or one loaded from a file: its
	 * `Texture2D::arePixelsFlipped` is honored when compositing it back over its halo, so it stays
	 * upright either way.
	 *
	 * @param window Window to draw the passes through.
	 * @param source Texture to derive a halo from and composite back over it.
	 * @param destination Render texture the composited result is written into.
	 */
	void run(RenderWindow& window, const std::shared_ptr<Texture2D>& source, RenderTexture& destination);

	bool isValid() const override;

protected:
	void apply(const PostProcessContext& context) override;

private:
	/**
	 * @brief Allocates (or reallocates, on a size change) the halo target.
	 *
	 * @param width Width the target must match, in texels.
	 * @param height Height the target must match, in texels.
	 */
	void ensureGlowTarget(uint32_t width, uint32_t height);

	std::shared_ptr<Shader> tintShader;
	std::shared_ptr<Shader> compositeShader;
	BlurEffect blur;

	/* One target, not two: the tint pass writes it, then the blur reads it and writes it back
	 * in place (legal -- see BlurEffect::run), so a separate "blurred halo" target would only
	 * ever hold a copy of this one. Sized to the destination, reallocated silently on a size
	 * change, with the same caveat BlurEffect's, BloomEffect's and DropShadowEffect's
	 * intermediate targets carry: one shared instance driven by two differently sized chains
	 * rebuilds it every run. */
	std::unique_ptr<RenderTexture> glowTarget;

	Color glowColor;
	float intensity;

	/* Reported once rather than every frame; see BlurEffect for the same flag and reasoning. */
	bool targetFailureReported;
};

} /* namespace gl2d */

#endif /* GLOWEFFECT_HPP_ */
