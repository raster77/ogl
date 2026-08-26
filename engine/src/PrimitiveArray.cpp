#include "gl2d/PrimitiveArray.hpp"

#include "gl2d/RenderStates.hpp"
#include "gl2d/RenderWindow.hpp"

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
}

void PrimitiveArray::append(const Vertex& vertex) {
	vertices.push_back(vertex);
}

void PrimitiveArray::clear() {
	vertices.clear();
}

Vertex& PrimitiveArray::operator[](std::size_t index) {
	return vertices[index];
}

const Vertex& PrimitiveArray::operator[](std::size_t index) const {
	return vertices[index];
}

void PrimitiveArray::draw(RenderWindow& target, const RenderStates& states) const {
	target.drawPrimitives(getTransform(), vertices.data(), vertices.size(), type, states.shader,
			states.blendMode);
}

} /* namespace gl2d */
