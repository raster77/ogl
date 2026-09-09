#include "gl2d/Path2D.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace gl2d {

namespace {

/**
 * @brief Segment count for tessellating a Bezier curve, from an upper bound on its length (its
 * control polygon, always at least as long as the curve itself).
 *
 * @param controlPolygonLength Sum of the distances between consecutive control points.
 * @return A segment count, roughly one every 8 units of that upper bound, clamped so a tiny curve
 * isn't over-tessellated and a huge one can't allocate unreasonably.
 */
uint32_t bezierSegmentCount(float controlPolygonLength) {
	return std::clamp(static_cast<uint32_t>(controlPolygonLength / 8.0f) + 1, 4u, 128u);
}

} /* namespace */

std::vector<Vec2> buildEllipseArcPoints(float x, float y, float radiusX, float radiusY,
		float rotation, float startAngle, float endAngle, bool counterclockwise) {
	float rawDelta = endAngle - startAngle;

	/* A raw span of a full turn or more means "the whole circle", which a plain fmod would collapse
	 * to zero -- e.g. arc(x, y, r, 0, 2*PI) must sweep the entire circle, not draw nothing. */
	float delta;
	if (!counterclockwise) {
		delta = (std::abs(rawDelta) >= 2.0f * PI) ? 2.0f * PI : std::fmod(rawDelta, 2.0f * PI);
		if (delta < 0.0f) {
			delta += 2.0f * PI;
		}
	} else {
		delta = (std::abs(rawDelta) >= 2.0f * PI) ? -2.0f * PI : std::fmod(rawDelta, 2.0f * PI);
		if (delta > 0.0f) {
			delta -= 2.0f * PI;
		}
	}

	/* One segment per 4 degrees of sweep, so a small arc isn't over-tessellated and a large one
	 * still reads as smooth; clamped so a degenerate or huge radius can't allocate unreasonably. */
	uint32_t segments = std::clamp(
			static_cast<uint32_t>(std::abs(delta) / toRadians(4.0f)) + 1, 1u, 256u);

	float cosRotation = std::cos(rotation);
	float sinRotation = std::sin(rotation);

	std::vector<Vec2> points;
	points.reserve(segments + 1);
	for (uint32_t i = 0; i <= segments; ++i) {
		float angle = startAngle + delta * (static_cast<float>(i) / static_cast<float>(segments));
		float localX = radiusX * std::cos(angle);
		float localY = radiusY * std::sin(angle);
		points.emplace_back(x + localX * cosRotation - localY * sinRotation,
				y + localX * sinRotation + localY * cosRotation);
	}

	return points;
}

std::vector<Vec2> buildQuadraticBezierPoints(const Vec2& p0, const Vec2& p1, const Vec2& p2) {
	uint32_t segments = bezierSegmentCount(distance(p0, p1) + distance(p1, p2));

	std::vector<Vec2> points;
	points.reserve(segments);
	for (uint32_t i = 1; i <= segments; ++i) {
		float t = static_cast<float>(i) / static_cast<float>(segments);
		float u = 1.0f - t;
		points.emplace_back(u * u * p0.x + 2.0f * u * t * p1.x + t * t * p2.x,
				u * u * p0.y + 2.0f * u * t * p1.y + t * t * p2.y);
	}

	return points;
}

std::vector<Vec2> buildCubicBezierPoints(const Vec2& p0, const Vec2& p1, const Vec2& p2,
		const Vec2& p3) {
	uint32_t segments = bezierSegmentCount(distance(p0, p1) + distance(p1, p2) + distance(p2, p3));

	std::vector<Vec2> points;
	points.reserve(segments);
	for (uint32_t i = 1; i <= segments; ++i) {
		float t = static_cast<float>(i) / static_cast<float>(segments);
		float u = 1.0f - t;
		points.emplace_back(
				u * u * u * p0.x + 3.0f * u * u * t * p1.x + 3.0f * u * t * t * p2.x + t * t * t * p3.x,
				u * u * u * p0.y + 3.0f * u * u * t * p1.y + 3.0f * u * t * t * p2.y + t * t * t * p3.y);
	}

	return points;
}

void Path2D::beginPath() {
	subpaths.clear();
}

void Path2D::moveTo(float x, float y) {
	subpaths.push_back(Subpath());
	subpaths.back().points.emplace_back(x, y);
}

void Path2D::lineTo(float x, float y) {
	if (subpaths.empty()) {
		moveTo(x, y);
		return;
	}

	subpaths.back().points.emplace_back(x, y);
}

void Path2D::arc(float x, float y, float radius, float startAngle, float endAngle,
		bool counterclockwise) {
	std::vector<Vec2> arcPoints = buildEllipseArcPoints(x, y, radius, radius, 0.0f, startAngle,
			endAngle, counterclockwise);

	if (subpaths.empty()) {
		subpaths.push_back(Subpath());
	}
	subpaths.back().points.insert(subpaths.back().points.end(), arcPoints.begin(), arcPoints.end());
}

void Path2D::ellipse(float x, float y, float radiusX, float radiusY, float rotation,
		float startAngle, float endAngle, bool counterclockwise) {
	std::vector<Vec2> arcPoints = buildEllipseArcPoints(x, y, radiusX, radiusY, rotation,
			startAngle, endAngle, counterclockwise);

	if (subpaths.empty()) {
		subpaths.push_back(Subpath());
	}
	subpaths.back().points.insert(subpaths.back().points.end(), arcPoints.begin(), arcPoints.end());
}

void Path2D::quadraticCurveTo(float controlX, float controlY, float x, float y) {
	if (subpaths.empty()) {
		moveTo(x, y);
		return;
	}

	Vec2 start = subpaths.back().points.back();
	std::vector<Vec2> curvePoints = buildQuadraticBezierPoints(start, Vec2(controlX, controlY),
			Vec2(x, y));
	subpaths.back().points.insert(subpaths.back().points.end(), curvePoints.begin(), curvePoints.end());
}

void Path2D::bezierCurveTo(float control1X, float control1Y, float control2X, float control2Y,
		float x, float y) {
	if (subpaths.empty()) {
		moveTo(x, y);
		return;
	}

	Vec2 start = subpaths.back().points.back();
	std::vector<Vec2> curvePoints = buildCubicBezierPoints(start, Vec2(control1X, control1Y),
			Vec2(control2X, control2Y), Vec2(x, y));
	subpaths.back().points.insert(subpaths.back().points.end(), curvePoints.begin(), curvePoints.end());
}

void Path2D::rect(float x, float y, float width, float height) {
	subpaths.push_back(Subpath());
	Subpath& subpath = subpaths.back();
	subpath.points.emplace_back(x, y);
	subpath.points.emplace_back(x + width, y);
	subpath.points.emplace_back(x + width, y + height);
	subpath.points.emplace_back(x, y + height);
	subpath.closed = true;

	startSubpathAfterClose();
}

void Path2D::roundRect(float x, float y, float width, float height, float radius) {
	float maxRadius = 0.5f * std::min(std::abs(width), std::abs(height));
	float r = std::clamp(radius, 0.0f, maxRadius);

	subpaths.push_back(Subpath());
	Subpath& subpath = subpaths.back();

	if (r <= 0.0f) {
		subpath.points = { Vec2(x, y), Vec2(x + width, y), Vec2(x + width, y + height),
				Vec2(x, y + height) };
	} else {
		/* One quarter-circle arc per corner, walked clockwise from the top-right -- the same
		 * winding order rect() uses -- so the four arcs plus the straight edges implied between
		 * them (the same "implicit segment to the next point" rule arc() relies on) trace a
		 * continuous rounded outline. */
		auto appendCorner = [&](float cx, float cy, float startAngle, float endAngle) {
			std::vector<Vec2> corner = buildEllipseArcPoints(cx, cy, r, r, 0.0f, startAngle,
					endAngle, false);
			subpath.points.insert(subpath.points.end(), corner.begin(), corner.end());
		};

		appendCorner(x + width - r, y + r, -PI * 0.5f, 0.0f);
		appendCorner(x + width - r, y + height - r, 0.0f, PI * 0.5f);
		appendCorner(x + r, y + height - r, PI * 0.5f, PI);
		appendCorner(x + r, y + r, PI, PI * 1.5f);
	}

	subpath.closed = true;

	startSubpathAfterClose();
}

void Path2D::closePath() {
	if (subpaths.empty()) {
		return;
	}

	subpaths.back().closed = true;
	startSubpathAfterClose();
}

void Path2D::startSubpathAfterClose() {
	if (subpaths.empty() || subpaths.back().points.empty()) {
		return;
	}

	Vec2 firstPoint = subpaths.back().points.front();
	subpaths.push_back(Subpath());
	subpaths.back().points.push_back(firstPoint);
}

const std::vector<Path2D::Subpath>& Path2D::getSubpaths() const {
	return subpaths;
}

} /* namespace gl2d */
