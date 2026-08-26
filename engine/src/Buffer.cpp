#include "gl2d/Buffer.hpp"

#include <glad/gl.h>

#include <cassert>

namespace gl2d {

const ShaderDataTypeInfo& shaderDataTypeInfo(ShaderDataType type) {
	static constexpr ShaderDataTypeInfo NONE_INFO   = { 0,     0, 0,        false };
	static constexpr ShaderDataTypeInfo FLOAT_INFO  = { 4,     1, GL_FLOAT, false };
	static constexpr ShaderDataTypeInfo FLOAT2_INFO = { 4 * 2, 2, GL_FLOAT, false };
	static constexpr ShaderDataTypeInfo FLOAT3_INFO = { 4 * 3, 3, GL_FLOAT, false };
	static constexpr ShaderDataTypeInfo FLOAT4_INFO = { 4 * 4, 4, GL_FLOAT, false };
	static constexpr ShaderDataTypeInfo INT_INFO    = { 4,     1, GL_INT,   true };
	static constexpr ShaderDataTypeInfo INT2_INFO   = { 4 * 2, 2, GL_INT,   true };
	static constexpr ShaderDataTypeInfo INT3_INFO   = { 4 * 3, 3, GL_INT,   true };
	static constexpr ShaderDataTypeInfo INT4_INFO   = { 4 * 4, 4, GL_INT,   true };

	/* No GLSL version -- 4.60 included -- allows a boolean vertex shader input, and no vertex attribute
	 * format produces one: GL_BOOL is only ever a uniform's type, and the glVertexAttrib*Pointer
	 * family rejects it. A Bool attribute is therefore uploaded as the int the shader tests against
	 * 0, which is why it takes an int's four bytes. */
	static constexpr ShaderDataTypeInfo BOOL_INFO   = { 4,     1, GL_INT,   true };

	/* Four bytes the GPU expands to a vec4 in [0, 1] when the element is marked normalized. */
	static constexpr ShaderDataTypeInfo UBYTE4_INFO = { 4,     4, GL_UNSIGNED_BYTE, false };

	/* Deliberately no default label: -Wswitch then flags any ShaderDataType added later without an
	 * entry here, instead of letting it silently fall back to NONE_INFO. */
	switch (type) {
		case ShaderDataType::None:   break;
		case ShaderDataType::Float:  return FLOAT_INFO;
		case ShaderDataType::Float2: return FLOAT2_INFO;
		case ShaderDataType::Float3: return FLOAT3_INFO;
		case ShaderDataType::Float4: return FLOAT4_INFO;
		case ShaderDataType::Int:    return INT_INFO;
		case ShaderDataType::Int2:   return INT2_INFO;
		case ShaderDataType::Int3:   return INT3_INFO;
		case ShaderDataType::Int4:   return INT4_INFO;
		case ShaderDataType::Bool:   return BOOL_INFO;
		case ShaderDataType::UByte4: return UBYTE4_INFO;
	}

	return NONE_INFO;
}

uint32_t shaderDataTypeSize(ShaderDataType type) {
	return shaderDataTypeInfo(type).size;
}

BufferElement::BufferElement(ShaderDataType type, const std::string& name, bool normalized) :
		name(name), type(type), size(shaderDataTypeSize(type)), offset(0), normalized(normalized) {
}

uint32_t BufferElement::getComponentCount() const {
	return shaderDataTypeInfo(type).componentCount;
}

BufferLayout::BufferLayout(std::initializer_list<BufferElement> elements) :
		elements(elements) {
	calculateOffsetsAndStride();
}

void BufferLayout::calculateOffsetsAndStride() {
	std::size_t offset = 0;
	stride = 0;
	for (BufferElement& element : elements) {
		element.offset = offset;
		offset += element.size;
		stride += element.size;
	}
}

uint32_t BufferLayout::getStride() const {
	return stride;
}

const std::vector<BufferElement>& BufferLayout::getElements() const {
	return elements;
}

std::vector<BufferElement>::iterator BufferLayout::begin() {
	return elements.begin();
}

std::vector<BufferElement>::iterator BufferLayout::end() {
	return elements.end();
}

std::vector<BufferElement>::const_iterator BufferLayout::begin() const {
	return elements.begin();
}

std::vector<BufferElement>::const_iterator BufferLayout::end() const {
	return elements.end();
}

VertexBuffer::VertexBuffer(uint32_t size) : capacity(size), dynamic(true) {
	glGenBuffers(1, &rendererId);
	glBindBuffer(GL_ARRAY_BUFFER, rendererId);
	glBufferData(GL_ARRAY_BUFFER, size, nullptr, GL_DYNAMIC_DRAW);
}

VertexBuffer::VertexBuffer(const float* vertices, uint32_t size) : capacity(size), dynamic(false) {
	glGenBuffers(1, &rendererId);
	glBindBuffer(GL_ARRAY_BUFFER, rendererId);
	glBufferData(GL_ARRAY_BUFFER, size, vertices, GL_STATIC_DRAW);
}

VertexBuffer::~VertexBuffer() {
	glDeleteBuffers(1, &rendererId);
}

void VertexBuffer::bind() const {
	glBindBuffer(GL_ARRAY_BUFFER, rendererId);
}

void VertexBuffer::unbind() const {
	glBindBuffer(GL_ARRAY_BUFFER, 0);
}

void VertexBuffer::setData(const void* data, uint32_t size) {
	assert(size <= capacity);

	glBindBuffer(GL_ARRAY_BUFFER, rendererId);

	/* Re-specifies the store at exactly `size` bytes (rather than the full `capacity`) with `data`
	 * in one call: this still orphans the previous contents -- the driver sees a fresh allocation
	 * request and can hand one back right away instead of blocking until the GPU finishes reading
	 * whatever draw call is still consuming the old one -- but avoids paying for `capacity` bytes of
	 * driver-side allocation/copy when a caller writes less than that, as
	 * RenderWindow::flushQuadBatch usually does. See the Doxygen comment on this method in
	 * Buffer.hpp. */
	glBufferData(GL_ARRAY_BUFFER, size, data, dynamic ? GL_DYNAMIC_DRAW : GL_STATIC_DRAW);
}

const BufferLayout& VertexBuffer::getLayout() const {
	return layout;
}

void VertexBuffer::setLayout(const BufferLayout& newLayout) {
	layout = newLayout;
}

IndexBuffer::IndexBuffer(const uint32_t* indices, uint32_t count) :
		count(count) {
	/* Uploaded through GL_COPY_WRITE_BUFFER, not GL_ELEMENT_ARRAY_BUFFER: unlike every other
	 * binding point, the element buffer binding is part of the *VAO* state, so filling the buffer
	 * through it would silently attach this index buffer to whatever VAO happens to be bound --
	 * today the quad VAO in initRenderer, which setIndexBuffer then re-attaches anyway. GL buffers
	 * are typeless, so uploading through a neutral target is equivalent, and VertexArray::
	 * setIndexBuffer stays the only place that binds an index buffer to a VAO. */
	glGenBuffers(1, &rendererId);
	glBindBuffer(GL_COPY_WRITE_BUFFER, rendererId);
	glBufferData(GL_COPY_WRITE_BUFFER, count * sizeof(uint32_t), indices, GL_STATIC_DRAW);
	glBindBuffer(GL_COPY_WRITE_BUFFER, 0);
}

IndexBuffer::~IndexBuffer() {
	glDeleteBuffers(1, &rendererId);
}

void IndexBuffer::bind() const {
	glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, rendererId);
}

void IndexBuffer::unbind() const {
	glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
}

uint32_t IndexBuffer::getCount() const {
	return count;
}

} /* namespace gl2d */
