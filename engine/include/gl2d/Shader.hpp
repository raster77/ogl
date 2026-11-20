#ifndef SHADER_HPP_
#define SHADER_HPP_

#include "gl2d/ApiExport.hpp"

#include "gl2d/Math.hpp"

#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <unordered_map>

namespace gl2d {

/**
 * @brief An OpenGL shader program built from a vertex and a fragment shader source.
 *
 * The constructor issues OpenGL calls directly, so a `RenderWindow` must already exist (and be the
 * current context) before constructing one: there is no lazy/deferred creation. The program belongs
 * to the OpenGL context that was current when it was built, and deleting it needs that context to
 * still exist: destroy every `Shader` before the `RenderWindow` that owns the context -- declaring
 * it after the window is enough, since destruction runs in reverse order.
 */
class GL2D_API Shader {
public:
	/**
	 * @brief Compiles and links a shader program from GLSL sources.
	 *
	 * Compile and link errors are logged to `std::cerr` and leave the shader invalid; callers are
	 * expected to check `isValid` before using it.
	 *
	 * @param vertexSource GLSL source of the vertex stage.
	 * @param fragmentSource GLSL source of the fragment stage.
	 */
	Shader(const std::string& vertexSource, const std::string& fragmentSource);

	/**
	 * @brief Deletes the underlying OpenGL program.
	 */
	~Shader();

	Shader(const Shader&) = delete;
	Shader& operator=(const Shader&) = delete;

	/**
	 * @brief Tells whether both stages compiled and the program linked successfully.
	 *
	 * @return `true` if the program can be used for drawing, `false` otherwise.
	 */
	bool isValid() const;

	/**
	 * @brief Makes this program the current one for subsequent draw calls.
	 *
	 * Does nothing on an invalid shader, like every setter: a program that failed to link cannot be
	 * made current. Check `isValid()` before drawing with it.
	 */
	void bind() const;

	/**
	 * @brief Unbinds the current shader program.
	 */
	void unbind() const;

	/**
	 * @brief Sets an `int` uniform.
	 *
	 * Every setter binds this program first (`glUniform*` writes into whichever program is
	 * currently bound, not into this one specifically), so calling any setter changes the caller's
	 * currently bound program as a side effect -- an explicit `bind()` right before it is redundant,
	 * and code that assumes a *different* shader stays bound across a setter call on this one will
	 * be surprised.
	 *
	 * @param name Uniform name, as declared in the GLSL source.
	 * @param value Value to set.
	 */
	void setInt(std::string_view name, int value);

	/**
	 * @brief Sets an `int` array uniform.
	 *
	 * @param name Uniform name, as declared in the GLSL source.
	 * @param values Pointer to the first element of the array.
	 * @param count Number of elements to upload.
	 */
	void setIntArray(std::string_view name, const int* values, uint32_t count);

	/**
	 * @brief Sets a `float` uniform.
	 *
	 * @param name Uniform name, as declared in the GLSL source.
	 * @param value Value to set.
	 */
	void setFloat(std::string_view name, float value);

	/**
	 * @brief Sets a `vec2` uniform.
	 *
	 * @param name Uniform name, as declared in the GLSL source.
	 * @param value Value to set.
	 */
	void setFloat2(std::string_view name, const Vec2& value);

	/**
	 * @brief Sets a `vec3` uniform.
	 *
	 * @param name Uniform name, as declared in the GLSL source.
	 * @param value Value to set.
	 */
	void setFloat3(std::string_view name, const Vec3& value);

	/**
	 * @brief Sets a `vec4` uniform.
	 *
	 * @param name Uniform name, as declared in the GLSL source.
	 * @param value Value to set.
	 */
	void setFloat4(std::string_view name, const Vec4& value);

	/**
	 * @brief Sets a `mat4` uniform.
	 *
	 * @param name Uniform name, as declared in the GLSL source.
	 * @param matrix Matrix to upload, in column-major order.
	 */
	void setMat4(std::string_view name, const Mat4& matrix);

	/**
	 * @brief Tells whether a uniform exists in this program, without logging anything.
	 *
	 * `getUniformLocation` (used by every `setXxx` above) logs a missing uniform on its first lookup,
	 * which is the right default for a required uniform but would fire on every shader that simply
	 * doesn't use an *optional* one (e.g. `ShaderEffect`'s `u_TexelSize`). This resolves the same way,
	 * silently, and feeds the same cache -- but only the location, not the "already reported" flag, so
	 * probing a name here does not swallow the one diagnostic a later `setXxx` on that same
	 * (possibly misspelled) name still owes its caller.
	 *
	 * @param name Uniform name, as declared in the GLSL source.
	 * @return `true` if the uniform is declared and not optimized out.
	 */
	bool hasUniform(std::string_view name);

private:
	/**
	 * @brief Compiles a single shader stage.
	 *
	 * @param stageType GL shader stage type (e.g. `GL_VERTEX_SHADER`).
	 * @param source GLSL source of the stage.
	 * @return The compiled stage's OpenGL id, or 0 on failure.
	 */
	static uint32_t compileStage(uint32_t stageType, const std::string& source);

	/**
	 * @brief Resolves a uniform's location, caching the result and logging a miss once.
	 *
	 * @param name Uniform name, as declared in the GLSL source.
	 * @return The uniform's location, or -1 if it doesn't exist.
	 */
	int getUniformLocation(std::string_view name);

	/**
	 * @brief One cached uniform location, plus whether its absence has already been logged.
	 *
	 * The flag is what keeps `hasUniform`'s silent probe and `getUniformLocation`'s log-once
	 * diagnostic independent while both share this one cache: a probe fills in `location` and leaves
	 * `missReported` false, so the first `setXxx` on a missing name still reports it.
	 */
	struct CachedUniform {
		int location;
		bool missReported;
	};

	/**
	 * @brief Hash accepting `std::string`, `std::string_view` and `const char*` alike, so a lookup by
	 * view (heterogeneous `find`) never builds a `std::string` -- a name over the small-string limit
	 * would allocate on every call otherwise.
	 */
	struct NameHash {
		using is_transparent = void;

		std::size_t operator()(std::string_view name) const {
			return std::hash<std::string_view>{}(name);
		}
	};

	uint32_t rendererId;
	bool valid;
	std::unordered_map<std::string, CachedUniform, NameHash, std::equal_to<>> uniformLocationCache;
};

} /* namespace gl2d */

#endif /* SHADER_HPP_ */
