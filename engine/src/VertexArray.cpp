#include "gl2d/VertexArray.hpp"

#include <glad/gl.h>

#include <iostream>

namespace gl2d {

VertexArray::VertexArray() {
	glGenVertexArrays(1, &rendererId);
}

VertexArray::~VertexArray() {
	glDeleteVertexArrays(1, &rendererId);
}

void VertexArray::bind() const {
	glBindVertexArray(rendererId);
}

void VertexArray::unbind() const {
	glBindVertexArray(0);
}

void VertexArray::addVertexBuffer(const std::shared_ptr<VertexBuffer>& vertexBuffer) {
	glBindVertexArray(rendererId);
	vertexBuffer->bind();

	const BufferLayout& layout = vertexBuffer->getLayout();
	for (const BufferElement& element : layout) {
		const ShaderDataTypeInfo& info = shaderDataTypeInfo(element.type);

		/* Skipped rather than passed to GL as an invalid enum, but the location is still consumed so
		 * that the following attributes keep the locations their declaration order gives them. */
		if (info.glBaseType == 0) {
			std::cerr << "[gl2d] vertex attribute \"" << element.name
					<< "\" has no usable type; location " << vertexBufferIndex << " left unset"
					<< std::endl;
			++vertexBufferIndex;
			continue;
		}

		glEnableVertexAttribArray(vertexBufferIndex);

		if (info.integer) {
			/* An `in int`/`in ivec` input must go through glVertexAttribIPointer: glVertexAttribPointer
			 * converts its data to float, so the shader would read a reinterpreted value instead. */
			glVertexAttribIPointer(
					vertexBufferIndex,
					static_cast<int>(info.componentCount),
					info.glBaseType,
					static_cast<GLsizei>(layout.getStride()),
					reinterpret_cast<const void*>(element.offset));
		} else {
			glVertexAttribPointer(
					vertexBufferIndex,
					static_cast<int>(info.componentCount),
					info.glBaseType,
					element.normalized ? GL_TRUE : GL_FALSE,
					static_cast<GLsizei>(layout.getStride()),
					reinterpret_cast<const void*>(element.offset));
		}

		++vertexBufferIndex;
	}

	vertexBuffers.push_back(vertexBuffer);
}

void VertexArray::setIndexBuffer(const std::shared_ptr<IndexBuffer>& newIndexBuffer) {
	glBindVertexArray(rendererId);
	newIndexBuffer->bind();
	indexBuffer = newIndexBuffer;
}

const std::shared_ptr<IndexBuffer>& VertexArray::getIndexBuffer() const {
	return indexBuffer;
}

} /* namespace gl2d */
