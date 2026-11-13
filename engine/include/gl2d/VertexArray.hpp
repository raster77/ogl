#ifndef VERTEXARRAY_HPP_
#define VERTEXARRAY_HPP_

#include "gl2d/ApiExport.hpp"

#include "gl2d/Buffer.hpp"

#include <cstdint>
#include <memory>
#include <vector>

namespace gl2d {

/**
 * @brief An OpenGL vertex array object (VAO), tying together one or more `VertexBuffer`s and an
 * `IndexBuffer`.
 */
class GL2D_API VertexArray {
public:
	/**
	 * @brief Allocates an empty vertex array.
	 */
	VertexArray();

	/**
	 * @brief Deletes the underlying OpenGL vertex array.
	 */
	~VertexArray();

	VertexArray(const VertexArray&) = delete;
	VertexArray& operator=(const VertexArray&) = delete;

	/**
	 * @brief Binds this vertex array as the current one.
	 */
	void bind() const;

	/**
	 * @brief Unbinds the current vertex array.
	 */
	void unbind() const;

	/**
	 * @brief Attaches a vertex buffer, registering its layout's attributes on this vertex array.
	 *
	 * @param vertexBuffer Buffer to attach; must have a layout set via `VertexBuffer::setLayout`.
	 */
	void addVertexBuffer(const std::shared_ptr<VertexBuffer>& vertexBuffer);

	/**
	 * @brief Attaches the index buffer used by subsequent indexed draw calls.
	 *
	 * @param indexBuffer Buffer to attach.
	 */
	void setIndexBuffer(const std::shared_ptr<IndexBuffer>& indexBuffer);

	/**
	 * @brief Gets the currently attached index buffer.
	 *
	 * @return The current index buffer, or an empty pointer if none was set.
	 */
	const std::shared_ptr<IndexBuffer>& getIndexBuffer() const;

private:
	uint32_t rendererId;
	uint32_t vertexBufferIndex = 0;
	std::vector<std::shared_ptr<VertexBuffer>> vertexBuffers;
	std::shared_ptr<IndexBuffer> indexBuffer;
};

} /* namespace gl2d */

#endif /* VERTEXARRAY_HPP_ */
