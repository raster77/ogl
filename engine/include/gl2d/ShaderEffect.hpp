#ifndef SHADEREFFECT_HPP_
#define SHADEREFFECT_HPP_

#include "gl2d/ApiExport.hpp"

#include "gl2d/PostProcessEffect.hpp"
#include "gl2d/Shader.hpp"

#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace gl2d {

class Texture2D;

/**
 * @brief A post-processing effect that runs one fragment shader over its full-screen quad.
 *
 * The common case: most effects (blur tap, color grading, distortion, vignette) are one fragment
 * shader applied once. A pass built from this class must honour the following contract, the
 * post-processing equivalent of the one `RenderStates` documents for shapes:
 *
 * | Uniform / input | Provided by | Note |
 * |---|---|---|
 * | `uniform sampler2D u_Texture` | the engine (unit 0) | this pass's source |
 * | `uniform mat4 u_ViewProjection` | the engine | consumed by the default vertex stage |
 * | `in vec2 v_TexCoord` | the engine | **y = 0 is the bottom of the image** |
 * | `in vec4 v_Color` | the engine | always white for a pass |
 * | `uniform vec2 u_TexelSize` | the engine, *if declared and used* | `1 / source size`, for taps |
 * | everything else | the caller | via `getShader()->setFloat(...)` etc. each frame |
 *
 * The `v_TexCoord.y` direction deserves its own note, because it is a silent bug for a directional
 * effect otherwise: `RenderTexture`'s default view Y-flips its projection like every `gl2d` view, and
 * `RenderWindow::drawQuad` compensates by swapping the quad's texture coordinates whenever it samples
 * a `RenderTexture` (`Texture2D::arePixelsFlipped`) -- which is exactly what every pass in a chain
 * does. The two swaps compose, so a chained image stays upright regardless of how many passes it goes
 * through; but the compensation also means `v_TexCoord.y` grows *upward* on screen inside a pass, the
 * opposite of what a shader sampling an ordinary file-loaded `Texture2D` sees. A symmetric effect
 * (blur, vignette, scanlines) never notices; a directional one (a top-down darkening gradient, a
 * shadow offset, a rising heat-haze) is upside down if it assumes the file-loaded convention instead.
 */
class GL2D_API ShaderEffect : public PostProcessEffect {
public:
	/**
	 * @brief Builds an effect from a fragment shader source, reusing the engine's default vertex stage.
	 *
	 * @param fragmentSource GLSL 330 source honouring the pass contract documented on this class.
	 */
	explicit ShaderEffect(const std::string& fragmentSource);

	/**
	 * @brief Builds an effect from an already-built shader.
	 *
	 * @param shader Shader to run the pass with; must honour the pass contract documented on this class.
	 */
	explicit ShaderEffect(const std::shared_ptr<Shader>& shader);

	/**
	 * @brief Gives access to the underlying shader, to set custom uniforms before the chain runs.
	 *
	 * Custom uniforms (a time value, an intensity, ...) are the caller's job, exactly as with
	 * `RenderStates`: set them once per frame before `PostProcessChain::display`.
	 *
	 * @return This effect's shader.
	 */
	const std::shared_ptr<Shader>& getShader() const;

	/**
	 * @brief Binds an extra input texture under a uniform name, on texture unit 1 and up.
	 *
	 * For a pass needing more than the source: a LUT for color grading, a noise map for distortion.
	 * Up to `MAX_EXTRA_INPUTS` of them.
	 *
	 * An input whose texture turns out to be invalid at `apply` time is logged and its uniform is
	 * pointed back at unit 0 (the pass's own source) rather than left on the unit an earlier `apply`
	 * gave it, which some other input now owns.
	 *
	 * @param uniformName `sampler2D` uniform the texture is bound to.
	 * @param texture Texture to bind, or an empty pointer to remove a previously set input.
	 * @return `false` if the input was dropped because `MAX_EXTRA_INPUTS` is reached; `true` otherwise.
	 */
	bool setInput(const std::string& uniformName, const std::shared_ptr<Texture2D>& texture);

	/**
	 * @brief Binds the chain's untouched scene texture under a uniform name, on the next free unit.
	 *
	 * What a compositing pass uses (`bloom = blur + scene`). Resolved from the context at every
	 * `apply`, so it survives a `PostProcessChain::resize`, unlike a texture captured by hand through
	 * `setInput`.
	 *
	 * @param uniformName `sampler2D` uniform the scene texture is bound to, or an empty string to stop
	 * binding it.
	 */
	void setSceneInput(const std::string& uniformName);

	bool isValid() const override;

protected:
	void apply(const PostProcessContext& context) override;

private:
	/* Units 1..7 for setInput; unit 0 is always the pass's source. setSceneInput takes one more unit
	 * on top of these (8 with a full set of extra inputs), one past MAX_TEXTURE_SLOTS (RenderWindow.hpp)
	 * -- harmless today since a pass is an immediate draw that bypasses textureSlots and GL 3.3
	 * guarantees at least 16 units per stage, but keep it in mind if MAX_EXTRA_INPUTS ever grows. */
	static constexpr uint32_t MAX_EXTRA_INPUTS = 7;

	std::shared_ptr<Shader> shader;
	std::vector<std::pair<std::string, std::shared_ptr<Texture2D>>> extraInputs;
	std::string sceneUniformName;

	/* Resolved once, in the constructor, via Shader::hasUniform rather than re-checked every apply()
	 * call: u_TexelSize is optional, and this avoids the one-time "uniform not found" log setFloat2
	 * would otherwise print for every shader that doesn't declare it -- getUniformLocation caches a
	 * missing uniform's location and only logs on its first lookup (Shader.cpp), so the log would not
	 * repeat every frame either way; resolving here just keeps that one line from firing at all. */
	bool texelSizeUniformPresent;
};

} /* namespace gl2d */

#endif /* SHADEREFFECT_HPP_ */
