#ifndef LIGHT_HPP_
#define LIGHT_HPP_

#include "gl2d/ApiExport.hpp"

#include "gl2d/Color.hpp"
#include "gl2d/Transformable.hpp"

namespace gl2d {

/**
 * @brief A 2D light: a point light, or a spot light once a cone angle is set.
 *
 * Pure data, like `Transformable` itself: a `Light` draws nothing. It is submitted to a
 * `LightLayer`, which renders every light it holds into a light map. Position, rotation, origin and
 * scale come from `Transformable` and are in the *world* the layer's view looks at. Rotation is the
 * direction of a spot light, `0` pointing along `+X`; scale multiplies the radius, so a parent that
 * scales shrinks or grows its light with it.
 *
 * Brightness at distance `d` from the light is `intensity * (1 - d / radius) ^ falloff`, times the
 * color, reaching exactly 0 at `radius`. The sum of every light
 * and the ambient color is held in a floating-point light map, so it can exceed 1: whether the
 * scene may then come out brighter than itself depends on how the map is applied, see `LightLayer`
 * (`composite` clamps at 1, `LightingEffect` does not).
 */
class GL2D_API Light : public Transformable {
public:
	/**
	 * @brief Builds a white omnidirectional light.
	 *
	 * @param radius Distance, in world units, at which the light reaches 0; see `setRadius`.
	 * @param color Light color; see `setColor`.
	 */
	explicit Light(float radius = 200.0f, const Color& color = Color::WHITE);

	/**
	 * @brief Sets the light color.
	 *
	 * Only the RGB channels count; alpha is ignored.
	 *
	 * @param newColor New color.
	 */
	void setColor(const Color& newColor);

	/**
	 * @brief Gets the light color.
	 *
	 * @return The current color.
	 */
	const Color& getColor() const;

	/**
	 * @brief Sets the brightness multiplier.
	 *
	 * Values above 1 saturate the center sooner, and widen the fully-lit area. Negative values are
	 * clamped to 0.
	 *
	 * @param newIntensity New multiplier; 1 by default.
	 */
	void setIntensity(float newIntensity);

	/**
	 * @brief Gets the brightness multiplier.
	 *
	 * @return The current intensity.
	 */
	float getIntensity() const;

	/**
	 * @brief Sets how far the light reaches, before `Transformable`'s scale.
	 *
	 * @param newRadius New radius, in world units. Negative values are clamped to 0, which lights
	 * nothing.
	 */
	void setRadius(float newRadius);

	/**
	 * @brief Gets the light's radius, before `Transformable`'s scale.
	 *
	 * @return The current radius, in world units.
	 */
	float getRadius() const;

	/**
	 * @brief Sets the exponent shaping the fall-off from center to edge.
	 *
	 * 1 is linear, 2 (the default) a soft lamp, larger values concentrate the light near its
	 * center.
	 *
	 * @param newFalloff New exponent. Values below 0.01 are clamped to 0.01.
	 */
	void setFalloff(float newFalloff);

	/**
	 * @brief Gets the fall-off exponent.
	 *
	 * @return The current exponent.
	 */
	float getFalloff() const;

	/**
	 * @brief Turns the light into a spot light, or back into an omnidirectional one.
	 *
	 * The cone is centered on the light's direction (`Transformable::getRotation`).
	 *
	 * @param degrees Full opening angle of the cone, in degrees. 360 or more (the default) is
	 * omnidirectional; values below 0 are clamped to 0, which lights nothing.
	 */
	void setConeAngle(float degrees);

	/**
	 * @brief Gets the cone's full opening angle.
	 *
	 * @return The angle in degrees; 360 for an omnidirectional light.
	 */
	float getConeAngle() const;

	/**
	 * @brief Sets how much of the cone is a soft edge.
	 *
	 * @param newSoftness Fraction of the cone's half angle fading to 0 at its edge: 0 is a hard
	 * edge, 1 fades from the axis. Clamped to `[0, 1]`; 0.25 by default. Ignored by an
	 * omnidirectional light.
	 */
	void setConeSoftness(float newSoftness);

	/**
	 * @brief Gets the cone's edge softness.
	 *
	 * @return The softness, in `[0, 1]`.
	 */
	float getConeSoftness() const;

	/**
	 * @brief Sets whether `Occluder`s cast shadows from this light.
	 *
	 * A light that casts none is cheaper: a shadowed one is rendered in a full-size scratch target of
	 * its own (see `LightLayer`), and only if an occluder is actually within its reach.
	 *
	 * @param newCastShadows `true` (the default) for shadows, `false` for a light that shines through
	 * everything.
	 */
	void setCastShadows(bool newCastShadows);

	/**
	 * @brief Sets how soft this light's shadows are.
	 *
	 * 0 (the default) is a hard edge. Above 0, a shadowed light is blurred in the light map before it
	 * is added, so every shadow edge fades over roughly `pixels` on each side -- not physically a
	 * penumbra (the blur also softens an edge against the occluder itself), but cheap and plausible.
	 * Expressed in light-map pixels, not world units, so it narrows on screen as the view zooms in.
	 * A softly shadowed light costs two extra blur passes over the region it covers, and the region
	 * grows by twice this value on each side.
	 *
	 * @param pixels Blur reach, in pixels; negative values are clamped to 0.
	 */
	void setShadowSoftness(float pixels);

	/**
	 * @brief Gets the shadow softness.
	 *
	 * @return The blur reach, in pixels; 0 for hard shadows.
	 */
	float getShadowSoftness() const;

	/**
	 * @brief Tells whether occluders cast shadows from this light.
	 *
	 * @return `true` if they do.
	 */
	bool getCastShadows() const;

private:
	Color color;
	float intensity;
	float radius;
	float falloff;
	float coneAngle;
	float coneSoftness;
	bool castShadows;
	float shadowSoftness;
};

} /* namespace gl2d */

#endif /* LIGHT_HPP_ */
