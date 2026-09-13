#include "gl2d/PrimitiveArray.hpp"

#include "gl2d/RenderStates.hpp"
#include "gl2d/RenderWindow.hpp"

#include <cassert>

namespace gl2d {

PrimitiveArray::PrimitiveArray(PrimitiveType type) : type(type) {
}

void PrimitiveArray::setPrimitiveType(PrimitiveType newType) {
	type = newType;
}

PrimitiveType PrimitiveArray::getPrimitiveType() const {
	return type;
}

std::size_t PrimitiveArray::getVertexCount() const {
	return vertices.size();
}

void PrimitiveArray::resize(std::size_t count) {
	vertices.resize(count);
	geometryDirty = true;
}

void PrimitiveArray::append(const Vertex& vertex) {
	vertices.push_back(vertex);
	geometryDirty = true;
}

void PrimitiveArray::clear() {
	vertices.clear();
	geometryDirty = true;
}

Vertex& PrimitiveArray::operator[](std::size_t index) {
	/* Asserted, not clamped, for the same reason ConvexShape::setPoint is: there is no meaningful
	 * vertex to return for an out-of-range index, and std::vector/sf::VertexArray make the same
	 * contract. The assert just makes the documented precondition fail loudly in a debug build. */
	assert(index < vertices.size());

	/* Conservative: a non-const access might only read through the returned reference, but there is
	 * no way to tell from here, so this assumes the worst -- same as marking a cache dirty on any
	 * non-const std::vector::operator[] call would be, if std::vector needed to track that. */
	geometryDirty = true;

	return vertices[index];
}

const Vertex& PrimitiveArray::operator[](std::size_t index) const {
	assert(index < vertices.size());

	return vertices[index];
}

void PrimitiveArray::draw(RenderWindow& target, const RenderStates& states) const {
	target.drawPrimitives(gpuCache, geometryDirty, getGlobalTransform(), vertices.data(), vertices.size(),
			type, states.shader, states.blendMode);
	geometryDirty = false;
}

} /* namespace gl2d */
