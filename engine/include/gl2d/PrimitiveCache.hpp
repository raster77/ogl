#ifndef PRIMITIVECACHE_HPP_
#define PRIMITIVECACHE_HPP_

#include "gl2d/Buffer.hpp"
#include "gl2d/Math.hpp"
#include "gl2d/VertexArray.hpp"

#include <cstddef>
#include <cstdint>
#include <memory>

namespace gl2d {

/**
 * @brief Opaque, per-object GPU cache for `RenderWindow::drawPrimitives`, letting a `Drawable` with
 * large, rarely-changing geometry (`PrimitiveArray` is the built-in example) skip re-transforming
 * and re-uploading its vertices on frames where neither its data nor its transform changed.
 *
 * Meant to be held as a member of the owning `Drawable`, default-constructed and reused across its
 * whole lifetime: `RenderWindow` lazily allocates the GPU buffer inside it on first use and grows it
 * as needed, the same way its own scratch primitive buffer grows. Every field is private and only
 * ever touched by `RenderWindow` -- to a caller this is an inert token, not something to read or
 * mutate directly.
 */
class PrimitiveCache {
public:
	/**
	 * @brief Builds an empty cache, holding no GPU buffer yet.
	 */
	PrimitiveCache() = default;

private:
	friend class RenderWindow;

	std::shared_ptr<VertexArray> vertexArray;
	std::shared_ptr<VertexBuffer> vertexBuffer;
	uint32_t vertexCapacity = 0;

	Mat4 lastTransform = Mat4::identity();
	std::size_t lastVertexCount = 0;
	bool lastHasTexture = false;
	bool hasData = false;

	float minX = 0.0f;
	float maxX = 0.0f;
	float minY = 0.0f;
	float maxY = 0.0f;
};

} /* namespace gl2d */

#endif /* PRIMITIVECACHE_HPP_ */
