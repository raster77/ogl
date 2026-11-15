#ifndef LIGHTLAYER_HPP_
#define LIGHTLAYER_HPP_

#include "gl2d/ApiExport.hpp"

#include "gl2d/BlurEffect.hpp"
#include "gl2d/Color.hpp"
#include "gl2d/Light.hpp"
#include "gl2d/Occluder.hpp"
#include "gl2d/RenderTexture.hpp"
#include "gl2d/Shader.hpp"
#include "gl2d/Vertex.hpp"
#include "gl2d/View.hpp"

#include <cstdint>
#include <memory>
#include <vector>

namespace gl2d {

class RenderWindow;

/**
 * @brief Light-map 2D lighting: an ambient color plus any number of `Light`s, multiplied onto
 * the scene.
 *
 * A frame goes in three steps:
 *   1. draw the scene as usual;
 *   2. `render(window, view)` fills the light map -- cleared to the ambient color, then every light
 *      added on top of it additively, through `view` so lights sit in world coordinates;
 *   3. `composite(window)` multiplies the light map onto whatever the window holds, so a pixel
 *      lit by nothing shows the ambient color's share of itself and a pixel under a white light
 *      shows unchanged.
 * Anything drawn *after* `composite` (a HUD) is unlit.
 *
 * Built on existing primitives only -- a `RenderTexture`, one custom `Shader` and
 * `BlendMode::ADD`/`MULTIPLY` -- so lit shapes keep the default shader and keep batching. The
 * light map is a floating-point target (`Texture2D::Format::RGBA16F`), so lights add up past 1
 * instead of clipping. What `composite` then does with it is capped: it applies the map as a
 * `BlendMode::MULTIPLY`, and a blend's source is clamped to `[0, 1]` before it reaches an 8-bit
 * target, so `composite` can darken the scene but never brighten it. To let lights brighten past
 * the scene's own colors, apply the map from a shader that reads the scene instead --
 * `LightingEffect`, as a `PostProcessChain` effect.
 *
 * Shadows: `Occluder`s added to the layer block every light that has `Light::getCastShadows` set.
 * For each edge of an occluder that faces away from a light, the region behind that edge (as seen
 * from the light) is a shadow volume; the layer renders such a light *alone* into a scratch target
 * of the light map's size, paints its volumes black there, and adds the result to the light map, so
 * a light's shadow removes only that light's contribution -- never the ambient color, nor the other
 * lights. A light with no occluder within its radius skips the scratch and is drawn directly.
 * Shadows are hard-edged unless the light sets `Light::setShadowSoftness`, which blurs the scratch
 * before it is added. An occluder's own body stays lit unless `Occluder::setBlocksBody`, and a light
 * standing inside an occluder ignores it.
 *
 * A shadowed light's passes are scissored to its own bounding box on the light map (grown by the
 * blur's reach for a soft one), so the cost of a shadowed light follows its size on screen rather
 * than the window's. The caller's scissor, if any, is suspended for `render` and restored after.
 *
 * Lights and occluders are held by non-owning pointer, as `Transformable::setParent` does: the caller keeps them
 * alive for as long as the layer holds them, and *in place* (a `std::vector<Light>` that
 * reallocates leaves the layer pointing at freed memory).
 *
 * Both `render` and `composite` target the **window's own framebuffer**: the light map is a
 * window-sized texture, `render` ends by switching back to the window (a pending batch is flushed
 * first, so the scene reaches the screen before the light multiplies it), and `composite` draws
 * there. Lighting a `RenderTexture` is not supported.
 */
class GL2D_API LightLayer {
public:
	/**
	 * @brief Allocates the light map.
	 *
	 * @param width Width, in texels; normally the window's. See `resize`.
	 * @param height Height, in texels.
	 */
	LightLayer(uint32_t width, uint32_t height);

	LightLayer(const LightLayer&) = delete;
	LightLayer& operator=(const LightLayer&) = delete;

	/**
	 * @brief Tells whether the light map and its shader were created successfully.
	 *
	 * An invalid layer renders and composites nothing, so the scene shows unlit rather than black.
	 *
	 * @return `true` if this layer can be used.
	 */
	bool isValid() const;

	/**
	 * @brief Reallocates the light map to a new size.
	 *
	 * Call it when the window is resized. Does nothing if the size is unchanged or either side is 0
	 * (a minimized window reports 0x0).
	 *
	 * @param width New width, in texels.
	 * @param height New height, in texels.
	 */
	void resize(uint32_t width, uint32_t height);

	/**
	 * @brief Sets the color of the unlit scene.
	 *
	 * Alpha is ignored. Black (the default) makes lights the only thing visible; white leaves
	 * the scene unlit-looking, so a light adds nothing.
	 *
	 * @param newColor New ambient color.
	 */
	void setAmbientColor(const Color& newColor);

	/**
	 * @brief Gets the ambient color.
	 *
	 * @return The current ambient color.
	 */
	const Color& getAmbientColor() const;

	/**
	 * @brief Adds a light. A light already held is not added twice.
	 *
	 * @param light Light to add; must outlive its time in this layer, and not move.
	 */
	void addLight(const Light& light);

	/**
	 * @brief Removes a light; does nothing if it is not held.
	 *
	 * @param light Light to remove.
	 */
	void removeLight(const Light& light);

	/**
	 * @brief Removes every light.
	 */
	void clearLights();

	/**
	 * @brief Gets the number of lights held.
	 *
	 * @return The light count.
	 */
	std::size_t getLightCount() const;

	/**
	 * @brief Adds an occluder. One already held is not added twice.
	 *
	 * @param occluder Occluder to add; must outlive its time in this layer, and not move in memory.
	 */
	void addOccluder(const Occluder& occluder);

	/**
	 * @brief Removes an occluder; does nothing if it is not held.
	 *
	 * @param occluder Occluder to remove.
	 */
	void removeOccluder(const Occluder& occluder);

	/**
	 * @brief Removes every occluder.
	 */
	void clearOccluders();

	/**
	 * @brief Gets the number of occluders held.
	 *
	 * @return The occluder count.
	 */
	std::size_t getOccluderCount() const;

	/**
	 * @brief Renders the ambient color and every light into the light map.
	 *
	 * Flushes the pending quad batch first and leaves the window's framebuffer active, as `clear()`
	 * leaves it. The window's own view is left untouched.
	 *
	 * @param window Window to render through.
	 * @param view The view the scene was drawn through, so a light at a world position lands on
	 * what it lights.
	 */
	void render(RenderWindow& window, const View& view);

	/**
	 * @brief Multiplies the light map, as last rendered, onto the window's framebuffer.
	 *
	 * Draws through a view of the light map's own size and restores the window's active view
	 * afterwards.
	 *
	 * @param window Window to composite onto.
	 */
	void composite(RenderWindow& window);

	/**
	 * @brief Gets the light map, e.g. to display it for debugging.
	 *
	 * @return The light map's texture, or an empty pointer if invalid.
	 */
	std::shared_ptr<Texture2D> getLightMap() const;

private:
	/**
	 * @brief Draws one light's quad into the active target, in `BlendMode::ADD`.
	 *
	 * @param window Window to draw through.
	 * @param light Light to draw; its radius must be positive.
	 */
	void drawLight(RenderWindow& window, const Light& light);

	/**
	 * @brief Fills `shadowVertices` with the black triangles shadowing `light`.
	 *
	 * @param light Light the shadows are cast from.
	 */
	void buildShadowVertices(const Light& light);

	std::unique_ptr<RenderTexture> lightMap;

	/* Allocated on the first shadowed light, then kept at the light map's size. */
	std::unique_ptr<RenderTexture> scratch;

	/* Set when allocating the scratch failed, so it is not retried (and logged) for every shadowed
	 * light of every frame; cleared by resize(), the one thing that can change the outcome. */
	bool scratchFailed = false;

	/* One occluder's points in world space, reused from occluder to occluder rather than allocated
	 * per occluder, per light, per frame. */
	std::vector<Vec2> occluderPoints;

	/* Softens a shadowed light in the scratch; one shared instance, its radius set per light. */
	BlurEffect shadowBlur;
	std::vector<Vertex> shadowVertices;
	std::vector<const Occluder*> occluders;
	std::shared_ptr<Shader> lightShader;
	std::vector<const Light*> lights;
	Color ambientColor;
};

} /* namespace gl2d */

#endif /* LIGHTLAYER_HPP_ */
