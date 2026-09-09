#ifndef BLENDMODE_HPP_
#define BLENDMODE_HPP_

namespace gl2d {

/**
 * @brief How a draw's color combines with what's already in the framebuffer, in the style of
 * SFML's `sf::BlendMode`.
 *
 * Conceptually `equation(sourceFactor * source, destinationFactor * destination)`, applied
 * independently to the color and alpha channels. `RenderWindow` keeps `GL_BLEND` enabled at all
 * times and expresses "no blending" as `BlendMode::NONE` (the source replaces the destination
 * outright) rather than disabling it, matching SFML.
 *
 * A quad batch shares a single draw call, so it can only carry one blend mode: `RenderWindow`
 * flushes the pending batch whenever an incoming quad's blend mode differs from the one already
 * accumulated, the same way it flushes when a texture doesn't fit in the remaining slots.
 */
class BlendMode {
public:
	/**
	 * @brief A blending factor, mapping directly onto the matching `GL_*` factor.
	 */
	enum class Factor {
		Zero,
		One,
		SrcColor,
		OneMinusSrcColor,
		DstColor,
		OneMinusDstColor,
		SrcAlpha,
		OneMinusSrcAlpha,
		DstAlpha,
		OneMinusDstAlpha,
	};

	/**
	 * @brief How the source and destination, once each scaled by its factor, are combined.
	 */
	enum class Equation {
		Add,
		Subtract,
		ReverseSubtract,
	};

	/**
	 * @brief Builds the default blend mode: standard alpha blending (`SrcAlpha`,
	 * `OneMinusSrcAlpha`, `Add`, applied to both color and alpha).
	 */
	constexpr BlendMode() = default;

	/**
	 * @brief Builds a blend mode using the same factors and equation for color and alpha.
	 *
	 * @param sourceFactor Factor applied to the source (incoming) color and alpha.
	 * @param destinationFactor Factor applied to the destination (already in the framebuffer)
	 * color and alpha.
	 * @param blendEquation How the scaled source and destination are combined; defaults to `Add`.
	 */
	constexpr BlendMode(Factor sourceFactor, Factor destinationFactor,
			Equation blendEquation = Equation::Add) :
			colorSrcFactor(sourceFactor), colorDstFactor(destinationFactor),
			colorEquation(blendEquation), alphaSrcFactor(sourceFactor),
			alphaDstFactor(destinationFactor), alphaEquation(blendEquation) {
	}

	/**
	 * @brief Builds a blend mode with independent factors/equation for color and alpha.
	 *
	 * @param colorSourceFactor Factor applied to the source color.
	 * @param colorDestinationFactor Factor applied to the destination color.
	 * @param colorBlendEquation How the scaled source and destination colors are combined.
	 * @param alphaSourceFactor Factor applied to the source alpha.
	 * @param alphaDestinationFactor Factor applied to the destination alpha.
	 * @param alphaBlendEquation How the scaled source and destination alphas are combined.
	 */
	constexpr BlendMode(Factor colorSourceFactor, Factor colorDestinationFactor,
			Equation colorBlendEquation, Factor alphaSourceFactor, Factor alphaDestinationFactor,
			Equation alphaBlendEquation) :
			colorSrcFactor(colorSourceFactor), colorDstFactor(colorDestinationFactor),
			colorEquation(colorBlendEquation), alphaSrcFactor(alphaSourceFactor),
			alphaDstFactor(alphaDestinationFactor), alphaEquation(alphaBlendEquation) {
	}

	/**
	 * @brief Tells whether every factor and equation matches another blend mode's.
	 *
	 * @param other Blend mode to compare against.
	 * @return `true` if all six fields are equal.
	 */
	constexpr bool operator==(const BlendMode& other) const = default;

	/** @brief Factor applied to the source (incoming) color. */
	Factor colorSrcFactor = Factor::SrcAlpha;

	/** @brief Factor applied to the destination (already in the framebuffer) color. */
	Factor colorDstFactor = Factor::OneMinusSrcAlpha;

	/** @brief How the scaled source and destination colors are combined. */
	Equation colorEquation = Equation::Add;

	/** @brief Factor applied to the source (incoming) alpha. */
	Factor alphaSrcFactor = Factor::SrcAlpha;

	/** @brief Factor applied to the destination (already in the framebuffer) alpha. */
	Factor alphaDstFactor = Factor::OneMinusSrcAlpha;

	/** @brief How the scaled source and destination alphas are combined. */
	Equation alphaEquation = Equation::Add;

	/** @brief Standard alpha blending: `src * srcAlpha + dst * (1 - srcAlpha)`. The default. */
	static const BlendMode ALPHA;

	/** @brief Additive blending: `src * srcAlpha + dst`, for glows, particles, light accumulation. */
	static const BlendMode ADD;

	/** @brief Multiplicative blending: `src * dst`, for shadows and tinting. */
	static const BlendMode MULTIPLY;

	/** @brief Screen blending: `src + dst - src * dst`, for highlights and glow-like brightening
	 * that never blows out past white (the inverse-multiply of `MULTIPLY`, always lightening). */
	static const BlendMode SCREEN;

	/** @brief No blending: the source replaces the destination outright. */
	static const BlendMode NONE;
};

/* Constant-initialized, not dynamically initialized: the constructors above are constexpr, so
 * these hold their value before any dynamic initialization runs -- see Color.hpp for the same
 * reasoning applied to its named colors. */
inline constexpr BlendMode BlendMode::ALPHA = BlendMode();
inline constexpr BlendMode BlendMode::ADD =
		BlendMode(BlendMode::Factor::SrcAlpha, BlendMode::Factor::One);
inline constexpr BlendMode BlendMode::MULTIPLY =
		BlendMode(BlendMode::Factor::DstColor, BlendMode::Factor::Zero);
inline constexpr BlendMode BlendMode::SCREEN =
		BlendMode(BlendMode::Factor::One, BlendMode::Factor::OneMinusSrcColor);
inline constexpr BlendMode BlendMode::NONE =
		BlendMode(BlendMode::Factor::One, BlendMode::Factor::Zero);

} /* namespace gl2d */

#endif /* BLENDMODE_HPP_ */
