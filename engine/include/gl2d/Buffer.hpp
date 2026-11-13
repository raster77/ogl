#ifndef BUFFER_HPP_
#define BUFFER_HPP_

#include "gl2d/ApiExport.hpp"

#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <string>
#include <vector>

namespace gl2d {

/**
 * @brief The scalar/vector types a vertex attribute can hold.
 *
 * `Bool` is a convenience spelling, not a GLSL type: no version of GLSL accepts a boolean vertex
 * shader input, so it is uploaded as an `int` the shader declares as `in int` and tests against 0.
 *
 * `UByte4` is four bytes the GPU normalizes to a `vec4` in [0, 1] -- the compact way to store a
 * color, four times smaller than `Float4`. It only makes sense with `normalized` set on its
 * `BufferElement`.
 */
enum class ShaderDataType {
	None = 0, Float, Float2, Float3, Float4, Int, Int2, Int3, Int4, Bool, UByte4
};

/**
 * @brief Everything the renderer needs to know about a `ShaderDataType` to hand it to OpenGL.
 */
struct ShaderDataTypeInfo {
	/** @brief Size of one such attribute, in bytes. */
	uint32_t size;

	/** @brief Number of scalar components (e.g. 3 for `Float3`). */
	uint32_t componentCount;

	/** @brief Matching OpenGL base type (`GL_FLOAT`, `GL_INT`, ...), or 0 if there is none. */
	uint32_t glBaseType;

	/** @brief Whether the type feeds an integer shader input, hence `glVertexAttribIPointer`. */
	bool integer;
};

/**
 * @brief Describes a shader data type.
 *
 * Single source of truth: size, component count, OpenGL base type and integer-ness all come from
 * here, so describing a new type is one entry rather than one case in each of several switches.
 *
 * @param type Type to describe.
 * @return Its description; all zeros for `ShaderDataType::None` or an unrecognized value.
 */
GL2D_API const ShaderDataTypeInfo& shaderDataTypeInfo(ShaderDataType type);

/**
 * @brief Gets the size, in bytes, of a shader data type.
 *
 * @param type Type to measure.
 * @return The size in bytes, or 0 for `ShaderDataType::None`.
 */
GL2D_API uint32_t shaderDataTypeSize(ShaderDataType type);

/**
 * @brief Describes one vertex attribute within a `BufferLayout`.
 */
struct GL2D_API BufferElement {
	/** @brief Attribute name, for readability (matched to shader inputs by location, not by name). */
	std::string name;

	/** @brief Attribute's scalar/vector type. */
	ShaderDataType type;

	/** @brief Size of this attribute, in bytes (`shaderDataTypeSize(type)`). */
	uint32_t size;

	/** @brief Byte offset of this attribute within one vertex, computed by `BufferLayout`. */
	std::size_t offset;

	/** @brief Whether integer types should be normalized to [0, 1]/[-1, 1] by the GPU. */
	bool normalized;

	/**
	 * @brief Builds a buffer element.
	 *
	 * @param type Attribute's scalar/vector type.
	 * @param name Attribute name, for readability (matched to shader inputs by location, not by name).
	 * @param normalized Whether integer types should be normalized to [0, 1]/[-1, 1] by the GPU.
	 */
	BufferElement(ShaderDataType type, const std::string& name, bool normalized = false);

	/**
	 * @brief Gets the number of scalar components in this element (e.g. 3 for `Float3`).
	 *
	 * @return The component count.
	 */
	uint32_t getComponentCount() const;
};

/**
 * @brief An ordered list of `BufferElement`s describing a vertex's layout.
 */
class GL2D_API BufferLayout {
public:
	BufferLayout() = default;

	/**
	 * @brief Builds a layout from a list of elements, computing their offsets and the overall stride.
	 *
	 * @param elements Vertex attributes, in the order they appear in the vertex.
	 */
	BufferLayout(std::initializer_list<BufferElement> elements);

	/**
	 * @brief Gets the size, in bytes, of one vertex described by this layout.
	 *
	 * @return The stride in bytes.
	 */
	uint32_t getStride() const;

	/**
	 * @brief Gets the elements making up this layout.
	 *
	 * @return The ordered list of elements.
	 */
	const std::vector<BufferElement>& getElements() const;

	/**
	 * @brief Gets an iterator to the first element, so a layout can be iterated directly.
	 *
	 * @return Iterator to the first element.
	 */
	std::vector<BufferElement>::iterator begin();

	/**
	 * @brief Gets an iterator past the last element.
	 *
	 * @return Iterator past the last element.
	 */
	std::vector<BufferElement>::iterator end();

	/**
	 * @brief Gets a const iterator to the first element.
	 *
	 * @return Const iterator to the first element.
	 */
	std::vector<BufferElement>::const_iterator begin() const;

	/**
	 * @brief Gets a const iterator past the last element.
	 *
	 * @return Const iterator past the last element.
	 */
	std::vector<BufferElement>::const_iterator end() const;

private:
	/**
	 * @brief Computes each element's byte offset and the layout's overall stride.
	 */
	void calculateOffsetsAndStride();

	std::vector<BufferElement> elements;
	uint32_t stride = 0;
};

/**
 * @brief An OpenGL vertex buffer object (VBO).
 */
class GL2D_API VertexBuffer {
public:
	/**
	 * @brief Allocates an uninitialized, dynamically-updatable vertex buffer.
	 *
	 * @param size Buffer size, in bytes.
	 */
	explicit VertexBuffer(uint32_t size);

	/**
	 * @brief Allocates a vertex buffer initialized with static data.
	 *
	 * @param vertices Vertex data to upload.
	 * @param size Data size, in bytes.
	 */
	VertexBuffer(const float* vertices, uint32_t size);

	/**
	 * @brief Deletes the underlying OpenGL buffer.
	 */
	~VertexBuffer();

	VertexBuffer(const VertexBuffer&) = delete;
	VertexBuffer& operator=(const VertexBuffer&) = delete;

	/**
	 * @brief Binds this buffer as the current `GL_ARRAY_BUFFER`.
	 */
	void bind() const;

	/**
	 * @brief Unbinds the current `GL_ARRAY_BUFFER`.
	 */
	void unbind() const;

	/**
	 * @brief Uploads data into this buffer, starting at offset 0.
	 *
	 * Re-specifies the store at exactly `size` bytes and uploads `data` in one `glBufferData` call,
	 * rather than allocating the full `capacity` and sub-uploading into it: either way, this orphans
	 * the previous contents (the driver sees a fresh allocation request, so it can hand back a new
	 * one immediately instead of blocking until the GPU finishes reading whatever draw call is still
	 * consuming the old contents), but re-specifying at `size` avoids paying for `capacity` bytes of
	 * driver-side work when a caller writes less than that. This matters because a single dynamic
	 * buffer can be written and drawn several times per frame (`RenderWindow::flushQuadBatch` can run
	 * more than once per frame, and `drawCircle`/`drawPrimitives` reuse their own buffer across every
	 * immediate draw) -- without orphaning, every write past the first would force a CPU/GPU sync
	 * stall.
	 *
	 * @param data Data to upload.
	 * @param size Data size, in bytes; asserted not to exceed the buffer's allocated `capacity`.
	 */
	void setData(const void* data, uint32_t size);

	/**
	 * @brief Gets this buffer's vertex layout.
	 *
	 * @return The current layout.
	 */
	const BufferLayout& getLayout() const;

	/**
	 * @brief Sets this buffer's vertex layout, used by `VertexArray::addVertexBuffer`.
	 *
	 * @param layout New layout describing this buffer's vertex attributes.
	 */
	void setLayout(const BufferLayout& layout);

private:
	uint32_t rendererId;
	BufferLayout layout;

	/** @brief Allocated size in bytes, re-used by setData's orphaning `glBufferData` call. */
	uint32_t capacity;

	/** @brief Whether this buffer was allocated `GL_DYNAMIC_DRAW` (true) or `GL_STATIC_DRAW` (false). */
	bool dynamic;
};

/**
 * @brief An OpenGL index buffer object (EBO), holding `uint32_t` vertex indices.
 */
class GL2D_API IndexBuffer {
public:
	/**
	 * @brief Allocates an index buffer initialized with static data.
	 *
	 * @param indices Index data to upload.
	 * @param count Number of indices.
	 */
	IndexBuffer(const uint32_t* indices, uint32_t count);

	/**
	 * @brief Deletes the underlying OpenGL buffer.
	 */
	~IndexBuffer();

	IndexBuffer(const IndexBuffer&) = delete;
	IndexBuffer& operator=(const IndexBuffer&) = delete;

	/**
	 * @brief Binds this buffer as the current `GL_ELEMENT_ARRAY_BUFFER`.
	 */
	void bind() const;

	/**
	 * @brief Unbinds the current `GL_ELEMENT_ARRAY_BUFFER`.
	 */
	void unbind() const;

	/**
	 * @brief Gets the number of indices in this buffer.
	 *
	 * @return The index count.
	 */
	uint32_t getCount() const;

private:
	uint32_t rendererId;
	uint32_t count;
};

} /* namespace gl2d */

#endif /* BUFFER_HPP_ */
