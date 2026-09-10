#ifndef TRAILBUFFER_HPP_
#define TRAILBUFFER_HPP_

#include "gl2d/Shader.hpp"
#include "gl2d/Sprite.hpp"
#include "gl2d/View.hpp"

#include <cstdint>
#include <memory>

namespace gl2d {
class RenderTexture;
class RenderWindow;
} /* namespace gl2d */

namespace boids {

/**
 * @brief A persistent accumulation buffer that turns anything drawn through it into fading
 * trails.
 *
 * The trail is not geometry. Nothing remembers where a boid has been: the scene is drawn into an
 * off-screen target that is *never cleared*, only dimmed a little each frame, so every frame's
 * boids are laid over a slightly faded copy of every frame before it. The cost is therefore two
 * full-screen passes, whatever the agent count -- where a trail built from remembered positions
 * would cost a dozen extra vertices per boid per frame, and could not survive the flock being
 * reordered into grid order every frame anyway (see `Flock`).
 *
 * Two details make the difference between this working and it looking broken:
 *
 * - **The fade needs a shader, not just a translucent black quad over the top.** Dimming by
 *   multiplication alone stalls in 8-bit: a channel at 1 multiplied by 0.94 rounds back to 1 and
 *   stays lit forever, leaving a permanent ghost of every path ever flown. The pass subtracts a
 *   small constant as well as multiplying, which is what actually reaches zero.
 * - **The accumulation lives in screen space, but the camera moves.** Rather than wipe the trails
 *   whenever the view is panned or zoomed, each frame re-projects the previous accumulation as a
 *   world-space quad covering exactly the rectangle the *previous* view was looking at, drawn
 *   under the current one. Trails then stay anchored to the world, and a still camera maps the
 *   quad back onto the same pixels it came from, so nothing is resampled while nothing moves.
 */
class TrailBuffer {
public:
	/**
	 * @brief Allocates the pair of accumulation targets.
	 *
	 * @param width Target width, in pixels; normally the window's.
	 * @param height Target height, in pixels.
	 */
	TrailBuffer(uint32_t width, uint32_t height);

	/**
	 * @brief Destroys the targets.
	 */
	~TrailBuffer();

	TrailBuffer(const TrailBuffer&) = delete;
	TrailBuffer& operator=(const TrailBuffer&) = delete;

	/**
	 * @brief Reports whether both targets and the fade shader were created successfully.
	 *
	 * @return `true` when usable.
	 */
	bool isValid() const;

	/**
	 * @brief Reallocates the targets at a new size, discarding what they held.
	 *
	 * A no-op when the size is unchanged, so it is safe to call on every resize event.
	 *
	 * @param width New width, in pixels.
	 * @param height New height, in pixels.
	 */
	void resize(uint32_t width, uint32_t height);

	/**
	 * @brief Sets how long a trail takes to fade out.
	 *
	 * Expressed as a time constant rather than a per-frame factor, so the trail keeps the same
	 * on-screen length whatever the frame rate.
	 *
	 * @param seconds Time constant of the exponential decay, in seconds.
	 */
	void setFadeSeconds(float seconds);

	/**
	 * @brief Returns the fade time constant, in seconds.
	 *
	 * @return The configured decay time.
	 */
	float getFadeSeconds() const;

	/**
	 * @brief Empties both targets, dropping every trail immediately.
	 *
	 * Leaves the window as the active render target.
	 *
	 * @param window Window owning the GL context.
	 */
	void clear(gl2d::RenderWindow& window);

	/**
	 * @brief Redirects drawing into the accumulation target, having first laid down a faded,
	 * re-projected copy of the previous frame's contents.
	 *
	 * Everything drawn between this and `endScene` becomes part of the trail.
	 *
	 * @param window Window to draw through.
	 * @param worldView Camera the scene is about to be drawn with.
	 * @param dt Elapsed time since the previous frame, in seconds.
	 */
	void beginScene(gl2d::RenderWindow& window, const gl2d::View& worldView, float dt);

	/**
	 * @brief Ends the accumulation pass and points drawing back at the window.
	 *
	 * @param window Window to draw through.
	 */
	void endScene(gl2d::RenderWindow& window);

	/**
	 * @brief Draws the accumulated image over whatever is already in the window, additively, and
	 * makes the frame just drawn the one the next `beginScene` fades.
	 *
	 * Leaves the window's default view active, since that is the view it composites through.
	 *
	 * @param window Window to draw into; must be the active render target.
	 */
	void composite(gl2d::RenderWindow& window);

private:
	std::unique_ptr<gl2d::RenderTexture> accumulation;
	std::unique_ptr<gl2d::RenderTexture> previous;

	std::shared_ptr<gl2d::Shader> fadeShader;
	gl2d::Sprite quad;

	/** @brief The view the previous frame accumulated under, which is the rectangle of world the
	 * previous image covers -- everything `beginScene`'s re-projection needs. */
	gl2d::View previousView;
	bool hasPreviousView = false;

	float fadeSeconds = 0.45f;
	uint32_t width;
	uint32_t height;
};

} /* namespace boids */

#endif /* TRAILBUFFER_HPP_ */
