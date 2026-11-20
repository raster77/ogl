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

	/**
	 * @brief Copying yields an *empty* cache, not a second handle on the source's GPU buffer.
	 *
	 * The buffers are held by `shared_ptr`, so a memberwise copy would leave both caches writing
	 * into one VBO: the copy's rebuild would overwrite the geometry the original still draws,
	 * since the original has no reason to rebuild itself. An empty copy (`hasData == false`) is
	 * rebuilt on its first draw instead, into a buffer of its own.
	 */
	PrimitiveCache(const PrimitiveCache&) {
	}

	/**
	 * @brief Resets this cache to empty rather than sharing the source's GPU buffer; see the copy
	 * constructor.
	 *
	 * @return This cache.
	 */
	PrimitiveCache& operator=(const PrimitiveCache&) {
		*this = PrimitiveCache();
		return *this;
	}

	/**
	 * @brief Moves the GPU buffer across, leaving nothing shared behind.
	 */
	PrimitiveCache(PrimitiveCache&&) = default;

	/**
	 * @brief Moves the GPU buffer across, leaving nothing shared behind.
	 *
	 * @return This cache.
	 */
	PrimitiveCache& operator=(PrimitiveCache&&) = default;

private:
	friend class RenderWindow;

	/* Context (RenderWindow::contextId) the VAO/VBO below were created in; VAOs are per-context. */
	uint64_t contextId = 0;

	std::shared_ptr<VertexArray> vertexArray;
	std::shared_ptr<VertexBuffer> vertexBuffer;
	uint32_t vertexCapacity = 0;

	Mat4 lastTransform = Mat4::identity();
	std::size_t lastVertexCount = 0;
	bool lastHasTexture = false;
	bool lastPixelsFlipped = false;
	bool hasData = false;

	float minX = 0.0f;
	float maxX = 0.0f;
	float minY = 0.0f;
	float maxY = 0.0f;
};

} /* namespace gl2d */

#endif /* PRIMITIVECACHE_HPP_ */
