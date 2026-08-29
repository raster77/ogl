#ifndef RENDERSTATES_HPP_
#define RENDERSTATES_HPP_

#include "gl2d/BlendMode.hpp"

#include <memory>

namespace gl2d {

class Shader;

/**
 * @brief Extra per-draw state passed to `RenderWindow::draw`, in the style of SFML's
 * `sf::RenderStates`.
 *
 * A quad drawn with a custom shader (`RectangleShape`/`Sprite`) samples its texture through
 * `uniform sampler2D u_Texture;`, bound at unit 0, and consumes `uniform mat4 u_ViewProjection;`
 * the same way the engine's default shader does. A vertex stage matching the default's attribute
 * layout (`layout(location = 0) in vec3 a_Position;` through `location = 3`, `in float
 * a_TexIndex;`) can be reused as-is via `RenderWindow::getDefaultVertexSource()` for a
 * fragment-only effect. `CircleShape` follows the same fragment-side contract but always binds a
 * white texture at unit 0. Custom uniforms (e.g. a time value) must be set by the caller via
 * `shader->setFloat(...)` etc. each frame, before `RenderWindow::draw` -- no separate `bind()` call
 * is needed, since every `Shader` setter binds the program itself (see `Shader.hpp`).
 *
 * Quads drawn with one custom shader are batched into a single draw call the way default-shader
 * ones are, with one extra restriction each: the batch holds a single texture, sampled from unit 0,
 * and it never crosses a `RenderWindow::draw` boundary -- which is what keeps the uniforms above
 * meaning what they meant when the quads were submitted. `CircleShape` and `PrimitiveArray` are
 * never batched, custom shader or not.
 */
struct RenderStates {
	/**
	 * @brief Builds render states that use the engine's default shared shader and standard alpha
	 * blending.
	 */
	RenderStates() = default;

	/**
	 * @brief Builds render states that use a custom shader, with standard alpha blending.
	 *
	 * Not `explicit`, so a shader can be passed directly to `RenderWindow::draw`, e.g.
	 * `window.draw(shape, myShader)`.
	 *
	 * @param shader Custom shader to draw with.
	 */
	RenderStates(const std::shared_ptr<Shader>& shader) : shader(shader) {
	}

	/**
	 * @brief Builds render states that use the engine's default shared shader with a custom blend
	 * mode.
	 *
	 * Not `explicit`, so a blend mode can be passed directly to `RenderWindow::draw`, e.g.
	 * `window.draw(shape, gl2d::BlendMode::ADD)`.
	 *
	 * @param blendMode Blend mode to draw with.
	 */
	RenderStates(const BlendMode& blendMode) : blendMode(blendMode) {
	}

	/**
	 * @brief Builds render states that use a custom shader and a custom blend mode.
	 *
	 * @param shader Custom shader to draw with.
	 * @param blendMode Blend mode to draw with.
	 */
	RenderStates(const std::shared_ptr<Shader>& shader, const BlendMode& blendMode) :
			shader(shader), blendMode(blendMode) {
	}

	/**
	 * @brief Custom shader to draw with, or an empty pointer to use the default shared shader.
	 */
	std::shared_ptr<Shader> shader = nullptr;

	/**
	 * @brief Blend mode combining this draw's color with what's already in the framebuffer;
	 * defaults to standard alpha blending (`BlendMode::ALPHA`).
	 *
	 * A quad batch shares a single draw call, so a batched quad whose blend mode differs from the
	 * one already accumulated flushes the pending batch first, the same as a shader that differs, or
	 * a texture that no longer fits in the remaining slots.
	 */
	BlendMode blendMode = BlendMode::ALPHA;
};

} /* namespace gl2d */

#endif /* RENDERSTATES_HPP_ */
