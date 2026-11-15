#ifndef LIGHTINGEFFECT_HPP_
#define LIGHTINGEFFECT_HPP_

#include "gl2d/ApiExport.hpp"

#include "gl2d/PostProcessEffect.hpp"
#include "gl2d/Shader.hpp"
#include "gl2d/View.hpp"

#include <memory>
#include <optional>

namespace gl2d {

class LightLayer;
class RenderTexture;
class RenderWindow;
class Texture2D;

/**
 * @brief Applies a `LightLayer` to the scene inside a `PostProcessChain`, letting lights brighten it.
 *
 * `LightLayer::composite` multiplies its light map onto the window with a blend, which clamps at
 * 1: it can only darken. This effect reads the scene as a texture instead and computes
 * `scene * lightMap * exposure` in a shader, so a light map value of 2 doubles the scene's color
 * (the result still clamps at 1 when written to the chain's 8-bit target, so a bright enough light
 * saturates to white rather than blooming further).
 *
 * `apply` renders the layer's light map itself, through the view set by `setView`, right before
 * multiplying it in: the caller adds lights to the layer and moves them, nothing else. The view
 * must be the one the scene was drawn through, i.e. the same as `PostProcessChain::setView` --
 * the effect has no way to read it off the chain. Unset, it falls back to the window's default view,
 * which is the chain's own until `PostProcessChain::setView` is called.
 *
 * Holds the layer by reference, not ownership: the layer outlives the effect, and is sized like the
 * chain (`LightLayer::resize` alongside `PostProcessChain::resize`). Like every effect, it is a
 * pass of its own: anything drawn into the window after `PostProcessChain::display` is unlit.
 */
class GL2D_API LightingEffect : public PostProcessEffect {
public:
	/**
	 * @brief Builds the lighting shader.
	 *
	 * @param layer Layer whose lights are applied; must outlive this effect.
	 */
	explicit LightingEffect(LightLayer& layer);

	/**
	 * @brief Sets the view the layer's lights are rendered through.
	 *
	 * @param newView The view the scene is drawn through; see `PostProcessChain::setView`.
	 */
	void setView(const View& newView);

	/**
	 * @brief Gets the view set by `setView`.
	 *
	 * @return The view, or `std::nullopt` while the window's default view is in use.
	 */
	const std::optional<View>& getView() const;

	/**
	 * @brief Sets a multiplier applied to the light map, as a global brightness.
	 *
	 * @param newExposure Multiplier; 1 by default. Negative values are clamped to 0.
	 */
	void setExposure(float newExposure);

	/**
	 * @brief Gets the exposure multiplier.
	 *
	 * @return The current exposure.
	 */
	float getExposure() const;

	/**
	 * @brief Renders the light map and applies it to `source`, directly, without a `PostProcessChain`.
	 *
	 * See `PostProcessEffect` for why `run` exists next to the protected `apply`. `source`'s
	 * `Texture2D::arePixelsFlipped` is honored, so a file-loaded texture is lit upright too. An
	 * unusable layer or source writes `source` through unchanged.
	 *
	 * @param window Window to draw the passes through.
	 * @param source Texture to light.
	 * @param destination Render texture the lit result is written into.
	 */
	void run(RenderWindow& window, const std::shared_ptr<Texture2D>& source, RenderTexture& destination);

	bool isValid() const override;

protected:
	void apply(const PostProcessContext& context) override;

private:
	LightLayer& layer;
	std::shared_ptr<Shader> lightingShader;
	std::optional<View> view;
	float exposure;
};

} /* namespace gl2d */

#endif /* LIGHTINGEFFECT_HPP_ */
