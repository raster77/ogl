#include "gl2d/Shader.hpp"

#include <glad/gl.h>

#include <cstddef>
#include <iostream>
#include <vector>

namespace gl2d {

/**
 * @brief Reads the info log of a compiled stage or a linked program.
 *
 * A driver may report no log at all for a failure, and an empty vector's `data()` may be null --
 * streaming a null `const char*` into an ostream is undefined behaviour -- so the result is always a
 * printable string.
 *
 * @param objectId Shader stage or program id.
 * @param isProgram `true` to read a program's log, `false` for a single stage's.
 * @return The log, empty if the driver reported none.
 */
static std::string readInfoLog(uint32_t objectId, bool isProgram) {
	int logLength = 0;
	if (isProgram) {
		glGetProgramiv(objectId, GL_INFO_LOG_LENGTH, &logLength);
	} else {
		glGetShaderiv(objectId, GL_INFO_LOG_LENGTH, &logLength);
	}

	if (logLength <= 0) {
		return std::string();
	}

	std::vector<char> infoLog(static_cast<std::size_t>(logLength), '\0');
	if (isProgram) {
		glGetProgramInfoLog(objectId, logLength, nullptr, infoLog.data());
	} else {
		glGetShaderInfoLog(objectId, logLength, nullptr, infoLog.data());
	}

	return std::string(infoLog.data());
}

uint32_t Shader::compileStage(uint32_t stageType, const std::string& source) {
	uint32_t stageId = glCreateShader(stageType);

	const char* sourcePointer = source.c_str();
	glShaderSource(stageId, 1, &sourcePointer, nullptr);
	glCompileShader(stageId);

	int compileStatus = 0;
	glGetShaderiv(stageId, GL_COMPILE_STATUS, &compileStatus);
	if (compileStatus == GL_FALSE) {
		std::cerr << "[gl2d] shader compilation failed: " << readInfoLog(stageId, false) << std::endl;

		glDeleteShader(stageId);
		return 0;
	}

	return stageId;
}

Shader::Shader(const std::string& vertexSource, const std::string& fragmentSource) :
		rendererId(0), valid(false) {
	uint32_t vertexStage = compileStage(GL_VERTEX_SHADER, vertexSource);
	uint32_t fragmentStage = compileStage(GL_FRAGMENT_SHADER, fragmentSource);

	/* Attaching a failed (0) stage would only raise GL_INVALID_VALUE and produce a program that
	 * silently draws nothing, so give up here and let callers see it through isValid. */
	if (vertexStage == 0 || fragmentStage == 0) {
		glDeleteShader(vertexStage);
		glDeleteShader(fragmentStage);
		return;
	}

	rendererId = glCreateProgram();
	glAttachShader(rendererId, vertexStage);
	glAttachShader(rendererId, fragmentStage);
	glLinkProgram(rendererId);

	int linkStatus = 0;
	glGetProgramiv(rendererId, GL_LINK_STATUS, &linkStatus);
	if (linkStatus == GL_FALSE) {
		std::cerr << "[gl2d] shader linking failed: " << readInfoLog(rendererId, true) << std::endl;
	} else {
		valid = true;
	}

	glDeleteShader(vertexStage);
	glDeleteShader(fragmentStage);
}

Shader::~Shader() {
	glDeleteProgram(rendererId);
}

bool Shader::isValid() const {
	return valid;
}

void Shader::bind() const {
	glUseProgram(rendererId);
}

void Shader::unbind() const {
	glUseProgram(0);
}

int Shader::getUniformLocation(const std::string& name) {
	auto cachedLocation = uniformLocationCache.find(name);
	if (cachedLocation != uniformLocationCache.end()) {
		return cachedLocation->second;
	}

	int location = glGetUniformLocation(rendererId, name.c_str());
	if (location == -1) {
		/* Reported on the first lookup only -- the cache below makes sure of it -- so a misspelled or
		 * optimized-out uniform is visible once instead of silently doing nothing every frame. */
		std::cerr << "[gl2d] uniform \"" << name << "\" not found in this shader; the value is ignored"
				<< std::endl;
	}

	uniformLocationCache[name] = location;
	return location;
}

/* Every setter binds first: glUniform* writes into the program that is currently bound, not into
 * rendererId, so a setter called on an unbound Shader would silently modify another program. */
void Shader::setInt(const std::string& name, int value) {
	bind();
	glUniform1i(getUniformLocation(name), value);
}

void Shader::setIntArray(const std::string& name, const int* values, uint32_t count) {
	bind();
	glUniform1iv(getUniformLocation(name), static_cast<int>(count), values);
}

void Shader::setFloat(const std::string& name, float value) {
	bind();
	glUniform1f(getUniformLocation(name), value);
}

void Shader::setFloat2(const std::string& name, const Vec2& value) {
	bind();
	glUniform2f(getUniformLocation(name), value.x, value.y);
}

void Shader::setFloat3(const std::string& name, const Vec3& value) {
	bind();
	glUniform3f(getUniformLocation(name), value.x, value.y, value.z);
}

void Shader::setFloat4(const std::string& name, const Vec4& value) {
	bind();
	glUniform4f(getUniformLocation(name), value.x, value.y, value.z, value.w);
}

void Shader::setMat4(const std::string& name, const Mat4& matrix) {
	bind();
	glUniformMatrix4fv(getUniformLocation(name), 1, GL_FALSE, matrix.getData());
}

bool Shader::hasUniform(const std::string& name) {
	auto cachedLocation = uniformLocationCache.find(name);
	if (cachedLocation != uniformLocationCache.end()) {
		return cachedLocation->second != -1;
	}

	int location = glGetUniformLocation(rendererId, name.c_str());
	uniformLocationCache[name] = location;
	return location != -1;
}

} /* namespace gl2d */
