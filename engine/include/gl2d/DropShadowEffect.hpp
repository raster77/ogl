#ifndef DROPSHADOWEFFECT_HPP_
#define DROPSHADOWEFFECT_HPP_

#include "gl2d/ApiExport.hpp"

#include "gl2d/BlurEffect.hpp"
#include "gl2d/Color.hpp"
#include "gl2d/Math.hpp"
#include "gl2d/PostProcessEffect.hpp"
#include "gl2d/RenderTexture.hpp"
#include "gl2d/Shader.hpp"

#include <cstdint>
#include <memory>

namespace gl2d {

class RenderWindow;
class Texture2D;

/**
 * @brief CSS `filter: drop-shadow()`-style effect: an offset, blurred, tinted copy of the source's
 * silhouette, composited behind it.
 *
 * Three passes -- a silhouette/offset pass into a target this effect owns, the two `BlurEffect`
 * owns internally, then this class's own composite -- the same three-stage shape `BloomEffect`
 * uses (bright-pass/blur/composite), with the silhouette pass standing in for the bright-pass:
 * instead of keeping only the bright pixels, it keeps the whole source's *alpha* and recolors it
 * to `shadowColor`, offset by `offset` texels. Unlike `BloomEffect`, this effect needs no separate
 * `scene` texture to composite against -- the thing the shadow is cast *behind* is the very same
 * `source` it is derived from -- so `run()`'s signature matches `BlurEffect`'s, not
 * `BloomEffect`'s.
 *
 * `offset` is expressed in the screen-space convention a drop shadow is normally described in
 * (`+x` right, `+y` down -- e.g. CSS's `drop-shadow(dx dy blur color)`), even though a
 * `RenderTexture`-backed pass's `v_TexCoord.y` grows *upward* (the opposite -- see `ShaderEffect`)
 * : `run()` flips the sign of the Y component when converting to a texture-coordinate sampling
 * offset for such a source (and leaves it alone for a file-loaded one), so callers of this class
 * never need to think about that convention. See the comment in `DropShadowEffect::run` for the
 * derivation.
 *
 * `apply()` is a one-line delegation to the public `run()`, for the same reason `BlurEffect` and
 * `BloomEffect` both have one: `PostProcessEffect::apply`'s `protected` access, `friend`ed only to
 * `PostProcessChain`, would otherwise make it impossible to drive this effect directly (as
 * `examples/dropshadow/Main.cpp` does) or for a future compositing effect that owns a
 * `DropShadowEffect` to run it.
 */
class GL2D_API DropShadowEffect : public PostProcessEffect {
public:
	/**
	 * @brief Builds the silhouette and composite shaders, and the internal blur pass.
	 *
	 * @param offset Shadow offset in texels, screen-space convention (`+x` right, `+y` down); see `setOffset`.
	 * @param blurRadius Tap spacing of the internal blur, in texels; see `setBlurRadius`.
	 * @param shadowColor Tint (and opacity) of the shadow; see `setShadowColor`.
	 */
	explicit DropShadowEffect(Vec2 offset = Vec2(6.0f, 6.0f), float blurRadius = 4.0f,
			Color shadowColor = Color(0, 0, 0, 200));

	/**
	 * @brief Sets how far the shadow is shifted from the source, in texels.
	 *
	 * Screen-space convention: `+x` moves the shadow right, `+y` moves it down -- matching what a
	 * CSS `drop-shadow(dx dy ...)` offset means, regardless of the pass-internal texture-coordinate
	 * convention this effect converts it to internally.
	 *
	 * @param offset Shadow offset, in texels.
	 */
	void setOffset(const Vec2& offset);

	/**
	 * @brief Gets the current shadow offset.
	 *
	 * @return Shadow offset, in texels, screen-space convention.
	 */
	const Vec2& getOffset() const;

	/**
	 * @brief Sets the tap spacing of the internal `BlurEffect`, i.e. how soft the shadow's edge is.
	 *
	 * @param radius Tap spacing, in texels; see `BlurEffect::setRadius`.
	 */
	void setBlurRadius(float radius);

	/**
	 * @brief Gets the current shadow softness.
	 *
	 * @return Tap spacing, in texels.
	 */
	float getBlurRadius() const;

	/**
	 * @brief Sets the shadow's tint and opacity.
	 *
	 * The alpha channel scales the source's own alpha at every pixel, so a half-transparent source
	 * casts a proportionally fainter shadow rather than a flat, uniformly-opaque one.
	 *
	 * @param color Shadow tint; typically black at a partial alpha.
	 */
	void setShadowColor(const Color& color);

	/**
	 * @brief Gets the current shadow tint.
	 *
	 * @return Shadow tint.
	 */
	const Color& getShadowColor() const;

	/**
	 * @brief Runs the silhouette, blur and composite passes directly, without a `PostProcessChain`.
	 *
	 * See this class's documentation for why this exists alongside the protected `apply`.
	 *
	 * `source` may be any texture, a `RenderTexture`'s or one loaded from a file: its
	 * `Texture2D::arePixelsFlipped` is honored both when offsetting the silhouette and when
	 * compositing it back, so the shadow falls on the same side and the source stays upright either
	 * way.
	 *
	 * @param window Window to draw the passes through.
	 * @param source Texture to cast a shadow from and composite back over it.
	 * @param destination Render texture the composited result is written into.
	 */
	void run(RenderWindow& window, const std::shared_ptr<Texture2D>& source, RenderTexture& destination);

	bool isValid() const override;

protected:
	void apply(const PostProcessContext& context) override;

private:
	/**
	 * @brief Allocates (or reallocates, on a size change) the shadow silhouette target.
	 *
	 * @param width Width the target must match, in texels.
	 * @param height Height the target must match, in texels.
	 */
	void ensureShadowTarget(uint32_t width, uint32_t height);

	std::shared_ptr<Shader> silhouetteShader;
	std::shared_ptr<Shader> compositeShader;
	BlurEffect blur;

	/* One target, not two: the silhouette pass writes it, then the blur reads it and writes it back
	 * in place (legal -- see BlurEffect::run), so a separate "blurred silhouette" target would only
	 * ever hold a copy of this one. Sized to the destination, reallocated silently on a size change,
	 * with the same caveat BlurEffect's and BloomEffect's intermediate targets carry: one shared
	 * instance driven by two differently sized chains rebuilds it every run. */
	std::unique_ptr<RenderTexture> shadowTarget;

	Vec2 offset;
	Color shadowColor;

	/* Reported once rather than every frame; see BlurEffect for the same flag and reasoning. */
	bool targetFailureReported;
};

} /* namespace gl2d */

#endif /* DROPSHADOWEFFECT_HPP_ */
