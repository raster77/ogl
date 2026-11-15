#include "gl2d/Occluder.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace gl2d {

Occluder::Occluder(std::size_t pointCount) :
		points(pointCount), blocksBody(false), trianglesValid(false) {
}

void Occluder::setPointCount(std::size_t count) {
	points.resize(count);
	trianglesValid = false;
}

std::size_t Occluder::getPointCount() const {
	return points.size();
}

void Occluder::setPoint(std::size_t index, const Vec2& point) {
	if (index < points.size()) {
		points[index] = point;
		trianglesValid = false;
	}
}

Vec2 Occluder::getPoint(std::size_t index) const {
	return index < points.size() ? points[index] : Vec2(0.0f, 0.0f);
}

void Occluder::setAsRectangle(const Vec2& size) {
	points = { Vec2(0.0f, 0.0f), Vec2(size.x, 0.0f), Vec2(size.x, size.y), Vec2(0.0f, size.y) };
	trianglesValid = false;
}

void Occluder::setAsRegularPolygon(const Vec2& center, float radius, std::size_t pointCount) {
	pointCount = std::max<std::size_t>(3, pointCount);
	points.resize(pointCount);

	for (std::size_t i = 0; i < pointCount; ++i) {
		float angle = 2.0f * std::numbers::pi_v<float> * static_cast<float>(i) / static_cast<float>(pointCount);
		points[i] = center + Vec2(std::cos(angle), std::sin(angle)) * radius;
	}
	trianglesValid = false;
}

void Occluder::setBlocksBody(bool newBlocksBody) {
	blocksBody = newBlocksBody;
}

bool Occluder::getBlocksBody() const {
	return blocksBody;
}

/**
 * @brief Twice the signed area of the triangle `(a, b, c)`; positive when it winds counter-clockwise.
 */
static float cross(const Vec2& a, const Vec2& b, const Vec2& c) {
	return (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
}

/**
 * @brief Tells whether `p` lies inside or on the triangle `(a, b, c)`, whichever way it winds.
 */
static bool insideTriangle(const Vec2& p, const Vec2& a, const Vec2& b, const Vec2& c) {
	float d1 = cross(a, b, p);
	float d2 = cross(b, c, p);
	float d3 = cross(c, a, p);
	bool hasNegative = d1 < 0.0f || d2 < 0.0f || d3 < 0.0f;
	bool hasPositive = d1 > 0.0f || d2 > 0.0f || d3 > 0.0f;
	return !(hasNegative && hasPositive);
}

const std::vector<std::size_t>& Occluder::getTriangles() const {
	if (trianglesValid) {
		return triangles;
	}

	triangles.clear();
	trianglesValid = true;

	std::size_t count = points.size();
	if (count < 3) {
		return triangles;
	}

	float area = 0.0f;
	for (std::size_t i = 0; i < count; ++i) {
		const Vec2& a = points[i];
		const Vec2& b = points[(i + 1) % count];
		area += a.x * b.y - b.x * a.y;
	}
	float winding = area >= 0.0f ? 1.0f : -1.0f;

	std::vector<std::size_t> remaining(count);
	for (std::size_t i = 0; i < count; ++i) {
		remaining[i] = i;
	}

	/* Ear clipping: repeatedly cut off a convex corner whose triangle holds no other point. A
	 * degenerate polygon (collinear points, a self-intersection) can leave no ear; a convex corner is
	 * then cut anyway, or failing even that the first corner, so the loop always ends and the result
	 * is merely imperfect. Preferring a convex corner keeps the triangle inside the polygon where it
	 * can: a reflex corner's triangle lies outside it, and would be drawn black past the body. */
	while (remaining.size() > 3) {
		std::size_t n = remaining.size();
		std::size_t earIndex = 0;
		bool found = false;
		bool convexFound = false;

		for (std::size_t i = 0; i < n && !found; ++i) {
			std::size_t previous = remaining[(i + n - 1) % n];
			std::size_t current = remaining[i];
			std::size_t next = remaining[(i + 1) % n];

			if (cross(points[previous], points[current], points[next]) * winding <= 0.0f) {
				continue;
			}

			if (!convexFound) {
				earIndex = i;
				convexFound = true;
			}

			bool empty = true;
			for (std::size_t other : remaining) {
				if (other == previous || other == current || other == next) {
					continue;
				}
				if (insideTriangle(points[other], points[previous], points[current], points[next])) {
					empty = false;
					break;
				}
			}

			if (empty) {
				earIndex = i;
				found = true;
			}
		}

		std::size_t previous = remaining[(earIndex + n - 1) % n];
		std::size_t current = remaining[earIndex];
		std::size_t next = remaining[(earIndex + 1) % n];
		triangles.push_back(previous);
		triangles.push_back(current);
		triangles.push_back(next);
		remaining.erase(remaining.begin() + static_cast<std::ptrdiff_t>(earIndex));
	}

	triangles.push_back(remaining[0]);
	triangles.push_back(remaining[1]);
	triangles.push_back(remaining[2]);

	return triangles;
}

std::vector<Vec2> Occluder::getGlobalPoints() const {
	Mat4 transform = getGlobalTransform();

	std::vector<Vec2> world;
	world.reserve(points.size());
	for (const Vec2& point : points) {
		Vec3 transformed = transformPoint2D(transform, point.x, point.y);
		world.emplace_back(transformed.x, transformed.y);
	}

	return world;
}

} /* namespace gl2d */
