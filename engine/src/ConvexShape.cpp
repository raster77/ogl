#include "gl2d/ConvexShape.hpp"

#include "gl2d/PrimitiveArray.hpp"
#include "gl2d/RenderStates.hpp"
#include "gl2d/RenderWindow.hpp"
#include "gl2d/Vertex.hpp"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <limits>

namespace gl2d {

namespace {

/**
 * @brief Unit-length perpendicular to the edge from `p0` to `p1`, or the zero vector if the two
 * points coincide.
 *
 * Which of the two possible perpendiculars this returns depends only on winding, not on which side
 * of the polygon is "outside" -- `buildOutlineVertices` corrects that afterwards by flipping it
 * against a known-interior reference point.
 *
 * @param p0 Edge start.
 * @param p1 Edge end.
 * @return The edge's unit normal.
 */
Vec2 edgeNormal(const Vec2& p0, const Vec2& p1) {
	Vec2 edge = p1 - p0;
	float length = std::sqrt(edge.x * edge.x + edge.y * edge.y);
	if (length == 0.0f) {
		return Vec2();
	}

	return Vec2(-edge.y / length, edge.x / length);
}

/**
 * @brief Builds the triangle strip ring forming a convex polygon's outline.
 *
 * For each point, the two adjacent edges' normals are mitred together into one direction that
 * keeps the ring a uniform `thickness` away from the boundary even at a sharp corner.
 * Each point contributes an (on the boundary, offset outward) pair; the first pair is duplicated at
 * the end to close the strip back onto itself.
 *
 * @param points Polygon's local points, in boundary order; must hold at least 3.
 * @param thickness Outline thickness; negative grows the ring inward instead of outward.
 * @param color Color written to every ring vertex.
 * @return `(points.size() + 1) * 2` vertices ready for `PrimitiveType::TriangleStrip`.
 */
std::vector<Vertex> buildOutlineVertices(const std::vector<Vec2>& points, float thickness,
		const Color& color) {
	std::size_t count = points.size();

	Vec2 centroid;
	for (const Vec2& point : points) {
		centroid = centroid + point;
	}
	centroid = centroid * (1.0f / static_cast<float>(count));

	std::vector<Vertex> ring(2 * (count + 1));
	for (std::size_t i = 0; i < count; ++i) {
		const Vec2& previous = points[(i == 0) ? count - 1 : i - 1];
		const Vec2& current = points[i];
		const Vec2& next = points[(i + 1) % count];

		Vec2 n1 = edgeNormal(previous, current);
		Vec2 n2 = edgeNormal(current, next);

		/* edgeNormal only picks a perpendicular consistent with winding; flip each one that points
		 * towards the polygon's interior instead of away from it. */
		if ((n1.x * (centroid.x - current.x) + n1.y * (centroid.y - current.y)) > 0.0f) {
			n1 = n1 * -1.0f;
		}
		if ((n2.x * (centroid.x - current.x) + n2.y * (centroid.y - current.y)) > 0.0f) {
			n2 = n2 * -1.0f;
		}

		/* Mitre the two edge normals into one: at a sharp enough convex corner the two nearly
		 * cancel out, which would blow the 1/factor term up towards infinity. The mitre's length
		 * (in thicknesses) is `sqrt(2 / factor)`, so past MITER_LIMIT fall back to just n1 (a small
		 * bevel instead of a spike, and never NaN/Inf geometry). The same 10 as the canvas API's
		 * default miterLimit. */
		static constexpr float MITER_LIMIT = 10.0f;
		float factor = 1.0f + (n1.x * n2.x + n1.y * n2.y);
		Vec2 normal = n1;
		if (factor > 0.0f && 2.0f / factor <= MITER_LIMIT * MITER_LIMIT) {
			normal = (n1 + n2) * (1.0f / factor);
		}

		ring[i * 2 + 0] = Vertex(current, color);
		ring[i * 2 + 1] = Vertex(current + normal * thickness, color);
	}

	ring[count * 2 + 0] = ring[0];
	ring[count * 2 + 1] = ring[1];

	return ring;
}

/**
 * @brief Grows a local-space bounding box to contain every vertex of `vertices`.
 *
 * @param vertices Vertices to take in; an empty set leaves the box untouched.
 * @param boundsMin Minimum corner, updated in place.
 * @param boundsMax Maximum corner, updated in place.
 */
void accumulateBounds(const std::vector<Vertex>& vertices, Vec2& boundsMin, Vec2& boundsMax) {
	for (const Vertex& vertex : vertices) {
		boundsMin.x = std::min(boundsMin.x, vertex.position.x);
		boundsMin.y = std::min(boundsMin.y, vertex.position.y);
		boundsMax.x = std::max(boundsMax.x, vertex.position.x);
		boundsMax.y = std::max(boundsMax.y, vertex.position.y);
	}
}

} /* namespace */

ConvexShape::ConvexShape(std::size_t pointCount) :
		points(pointCount), color(Color::WHITE), outlineColor(Color::WHITE), outlineThickness(0.0f) {
}

void ConvexShape::setPointCount(std::size_t count) {
	points.resize(count);
	verticesDirty = true;
}

std::size_t ConvexShape::getPointCount() const {
	return points.size();
}

void ConvexShape::setPoint(std::size_t index, const Vec2& point) {
	/* Asserted rather than clamped, unlike the rest of engine/: an out-of-range index has no sensible
	 * fallback point to stand in for, and this matches std::vector's contract. The assert only
	 * makes the precondition the Doxygen states fail loudly in a debug build. */
	assert(index < points.size());

	points[index] = point;
	verticesDirty = true;
}

const Vec2& ConvexShape::getPoint(std::size_t index) const {
	assert(index < points.size());

	return points[index];
}

FloatRect ConvexShape::getGlobalBounds() const {
	if (points.size() < 3) {
		return FloatRect();
	}

	updateVerticesIfDirty();

	Vec2 boundsMin, boundsMax;
	transformAabb(getGlobalTransform(), cachedBoundsMin, cachedBoundsMax, boundsMin, boundsMax);

	return FloatRect::fromMinMax(boundsMin, boundsMax);
}

void ConvexShape::setColor(const Color& newColor) {
	color = newColor;
	verticesDirty = true;
}

const Color& ConvexShape::getColor() const {
	return color;
}

void ConvexShape::setOutlineColor(const Color& newColor) {
	outlineColor = newColor;
	verticesDirty = true;
}

const Color& ConvexShape::getOutlineColor() const {
	return outlineColor;
}

void ConvexShape::setOutlineThickness(float newThickness) {
	outlineThickness = newThickness;
	verticesDirty = true;
}

float ConvexShape::getOutlineThickness() const {
	return outlineThickness;
}

void ConvexShape::updateVerticesIfDirty() const {
	if (!verticesDirty) {
		return;
	}

	cachedOutlineVertices = (outlineThickness != 0.0f)
			? buildOutlineVertices(points, outlineThickness, outlineColor)
			: std::vector<Vertex>();

	cachedFillVertices.clear();
	cachedFillVertices.reserve(points.size());
	for (const Vec2& point : points) {
		cachedFillVertices.emplace_back(point, color);
	}

	/* Starts inverted so the first vertex seen sets both corners; draw() bails out before using it
	 * when there are fewer than three points, so it is never read while still inverted. */
	cachedBoundsMin = Vec2(std::numeric_limits<float>::max(), std::numeric_limits<float>::max());
	cachedBoundsMax = Vec2(std::numeric_limits<float>::lowest(), std::numeric_limits<float>::lowest());
	accumulateBounds(cachedFillVertices, cachedBoundsMin, cachedBoundsMax);
	accumulateBounds(cachedOutlineVertices, cachedBoundsMin, cachedBoundsMax);

	verticesDirty = false;
}

void ConvexShape::draw(RenderWindow& target, const RenderStates& states) const {
	if (points.size() < 3) {
		return;
	}

	updateVerticesIfDirty();

	/* Culled here rather than left to drawPrimitives, which can only reach the same conclusion after
	 * transforming every vertex of both passes: this shape already knows its local bounds, cached
	 * behind the same dirty flag as the vertices themselves. Skipped for a custom shader, matching
	 * what drawQuad/drawCircle/drawPrimitives do -- a user vertex stage may move the geometry
	 * somewhere these bounds don't describe. */
	Mat4 transform = getGlobalTransform();

	bool hasCustomShader = states.shader && states.shader->isValid();
	if (!hasCustomShader && !target.isVisible(transform, cachedBoundsMin, cachedBoundsMax)) {
		return;
	}

	target.drawPrimitives(transform, cachedFillVertices.data(), cachedFillVertices.size(),
			PrimitiveType::TriangleFan, states.shader, states.blendMode);

	/* Drawn after the fill, as in SFML: an inward (negative) ring lies inside the fill and would
	 * otherwise be covered by it entirely. */
	if (outlineThickness != 0.0f) {
		target.drawPrimitives(transform, cachedOutlineVertices.data(), cachedOutlineVertices.size(),
				PrimitiveType::TriangleStrip, states.shader, states.blendMode);
	}
}

} /* namespace gl2d */
