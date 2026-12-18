#include "gl2d/Path2D.hpp"

#include <algorithm>
#include <cassert>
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
	/* Clamped in float *before* the cast: converting a NaN, an infinity or a value past uint32_t's
	 * range is undefined behaviour. A NaN fails the comparison and takes the minimum. */
	float segments = controlPolygonLength / 8.0f + 1.0f;
	if (!(segments > 4.0f)) {
		return 4u;
	}

	return static_cast<uint32_t>(std::min(segments, 128.0f));
}

/**
 * @brief Cumulative arc length at each of a subpath's points, starting at 0.
 *
 * @param points Subpath's points, in order; must hold at least 2.
 * @param closed Whether to append the closing segment back to `points.front()` as one further
 * entry, matching what `Canvas::stroke` draws for a closed subpath.
 * @return `points.size() + (closed ? 1 : 0)` cumulative lengths, non-decreasing.
 */
std::vector<float> buildCumulativeLengths(const std::vector<Vec2>& points, bool closed) {
	std::vector<float> lengths;
	lengths.reserve(points.size() + (closed ? 1 : 0));
	lengths.push_back(0.0f);
	for (std::size_t i = 1; i < points.size(); ++i) {
		lengths.push_back(lengths.back() + distance(points[i - 1], points[i]));
	}
	if (closed) {
		lengths.push_back(lengths.back() + distance(points.back(), points.front()));
	}

	return lengths;
}

/**
 * @brief One subpath segment, and where along it an arc-length position falls -- the shared lookup
 * `Path2D::getPointAt`/`getTangentAt` both need.
 */
struct SubpathSample {
	/** @brief Segment's start point. */
	Vec2 start;

	/** @brief Segment's end point -- `points.front()` again for a closed subpath's closing
	 * segment. */
	Vec2 end;

	/** @brief Position within the segment, in `[0, 1]`. */
	float localT;

	/** @brief Segment's index, i.e. which entry of the cumulative lengths starts it. */
	std::size_t segmentIndex;
};

/**
 * @brief Finds the segment an arc-length position falls into, and how far along it.
 *
 * @param points Subpath's points, in order; must hold at least 2.
 * @param lengths That subpath's cumulative lengths, as `buildCumulativeLengths` builds them.
 * @param t Position along the whole subpath, clamped to `[0, 1]`.
 * @return The segment and local position `t` lands in.
 */
SubpathSample sampleSubpathAt(const std::vector<Vec2>& points, const std::vector<float>& lengths,
		float t) {
	float totalLength = lengths.back();

	if (totalLength <= 0.0f) {
		return SubpathSample{ points.front(), points.front(), 0.0f, 0 };
	}

	/* Not std::clamp: it returns a NaN t unchanged (every comparison against a NaN is false), and a
	 * NaN would travel all the way out as a NaN position -- a shape silently gone from the screen
	 * rather than an error. Written so the NaN fails the first test and reads as 0, the start of
	 * the subpath, which is what a caller whose own t went bad sees as "the animation didn't
	 * start" instead of "the sprite vanished". */
	float clampedT = (t > 0.0f) ? std::min(t, 1.0f) : 0.0f;
	float targetLength = clampedT * totalLength;

	/* The first cumulative length strictly greater than the target ends the segment the target
	 * falls in. Searched rather than walked: a flattened path routinely holds hundreds of points,
	 * and this runs once per frame per animated object. Both searches start past lengths[0] (always
	 * 0), so the subtractions below can't underflow.
	 *
	 * Both also step over a run of *equal* cumulative lengths -- a stretch of zero-length segments
	 * -- rather than landing inside it, but they must step over it the way that stays inside the
	 * path: forward at the bottom end (t == 0 on a subpath whose first two points coincide, which a
	 * moveTo onto a following arc's own start point produces), backward at the top, where every
	 * remaining length ties with the total and upper_bound finds nothing. A full-circle arc sealed
	 * by closePath() ends on such a tie: its closing segment is float noise too short to change the
	 * running total, and taking its direction would swing the tangent 90 degrees at exactly t == 1.
	 * A real closing segment (a rect's fourth side) doesn't tie, and is picked as the last one. */
	std::vector<float>::const_iterator upper = std::upper_bound(lengths.begin() + 1, lengths.end(),
			targetLength);
	std::size_t index;
	if (upper != lengths.end()) {
		index = static_cast<std::size_t>(upper - lengths.begin()) - 1;
	} else {
		std::vector<float>::const_iterator lower = std::lower_bound(lengths.begin() + 1,
				lengths.end(), totalLength);
		index = static_cast<std::size_t>(lower - lengths.begin()) - 1;
	}

	Vec2 start = points[index];
	Vec2 end = points[(index + 1) % points.size()];
	float segmentLength = lengths[index + 1] - lengths[index];
	float localT = (segmentLength > 0.0f) ? (targetLength - lengths[index]) / segmentLength : 0.0f;

	return SubpathSample{ start, end, localT, index };
}

/**
 * @brief Unit direction of one of a subpath's segments.
 *
 * Split out of `sampleSubpathAt` because the tangent needs the segment's *true* length, which the
 * cumulative table can't give back: the difference of two accumulated sums loses too much on a long
 * path to normalize by, and can even come out as zero for a segment shorter than the running
 * total's last significant bit -- exactly the segments `sampleSubpathAt` steps over.
 *
 * @param points Subpath's points, in order; must hold at least 2.
 * @param segmentIndex Segment to take the direction of, as `sampleSubpathAt` reports it; the
 * closing segment of a closed subpath is the one indexing back to `points.front()`.
 * @return The unit direction, or the zero vector if the segment's two points coincide -- which
 * `sampleSubpathAt` only ever selects when *every* point of the subpath coincides, since a segment
 * it can otherwise land on has a strictly positive length in the table.
 */
Vec2 segmentUnitDirection(const std::vector<Vec2>& points, std::size_t segmentIndex) {
	const Vec2& start = points[segmentIndex];
	const Vec2& end = points[(segmentIndex + 1) % points.size()];
	float segmentLength = distance(start, end);

	return (segmentLength > 0.0f) ? (end - start) * (1.0f / segmentLength) : Vec2();
}

} /* namespace */

std::vector<Vec2> buildEllipseArcPoints(float x, float y, float radiusX, float radiusY,
		float rotation, float startAngle, float endAngle, bool counterclockwise) {
	/* A non-finite input has no sweep to tessellate: draw nothing rather than feed NaN positions
	 * into the path. */
	if (!std::isfinite(startAngle) || !std::isfinite(endAngle) || !std::isfinite(x)
			|| !std::isfinite(y) || !std::isfinite(radiusX) || !std::isfinite(radiusY)
			|| !std::isfinite(rotation)) {
		return std::vector<Vec2>();
	}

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
	/* |delta| <= 2 PI here, so the quotient is small and the cast safe. */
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
	cumulativeLengthsDirty = true;

	subpaths.clear();
}

void Path2D::moveTo(float x, float y) {
	cumulativeLengthsDirty = true;

	subpaths.push_back(Subpath());
	subpaths.back().points.emplace_back(x, y);
}

void Path2D::lineTo(float x, float y) {
	cumulativeLengthsDirty = true;

	if (subpaths.empty()) {
		moveTo(x, y);
		return;
	}

	subpaths.back().points.emplace_back(x, y);
}

void Path2D::arc(float x, float y, float radius, float startAngle, float endAngle,
		bool counterclockwise) {
	cumulativeLengthsDirty = true;

	std::vector<Vec2> arcPoints = buildEllipseArcPoints(x, y, radius, radius, 0.0f, startAngle,
			endAngle, counterclockwise);
	if (arcPoints.empty()) {
		return;
	}

	if (subpaths.empty()) {
		subpaths.push_back(Subpath());
	}
	subpaths.back().points.insert(subpaths.back().points.end(), arcPoints.begin(), arcPoints.end());
}

void Path2D::ellipse(float x, float y, float radiusX, float radiusY, float rotation,
		float startAngle, float endAngle, bool counterclockwise) {
	cumulativeLengthsDirty = true;

	std::vector<Vec2> arcPoints = buildEllipseArcPoints(x, y, radiusX, radiusY, rotation,
			startAngle, endAngle, counterclockwise);
	if (arcPoints.empty()) {
		return;
	}

	if (subpaths.empty()) {
		subpaths.push_back(Subpath());
	}
	subpaths.back().points.insert(subpaths.back().points.end(), arcPoints.begin(), arcPoints.end());
}

void Path2D::quadraticCurveTo(float controlX, float controlY, float x, float y) {
	cumulativeLengthsDirty = true;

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
	cumulativeLengthsDirty = true;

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
	cumulativeLengthsDirty = true;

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
	cumulativeLengthsDirty = true;

	/* The corner centres below are computed from the near edges, so a negative size (which extends
	 * left/up from x/y) must be normalized first: with width < 0, x + width - r lies outside the
	 * rectangle. The outline is the same set of pixels from either corner. */
	if (width < 0.0f) {
		x += width;
		width = -width;
	}
	if (height < 0.0f) {
		y += height;
		height = -height;
	}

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
	cumulativeLengthsDirty = true;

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

Vec2 Path2D::getPointAt(std::size_t subpathIndex, float t) const {
	/* Asserted rather than clamped, like ConvexShape::getPoint and PrimitiveArray::operator[]: an
	 * out-of-range subpath has no sensible point to return, and silently returning one would hide
	 * the caller's bug. The assert only makes the precondition the Doxygen states fail loudly in a
	 * debug build. */
	assert(subpathIndex < subpaths.size());

	const Subpath& subpath = subpaths[subpathIndex];
	if (subpath.points.empty()) {
		return Vec2();
	}
	if (subpath.points.size() == 1) {
		return subpath.points.front();
	}

	ensureCumulativeLengths();

	SubpathSample sample = sampleSubpathAt(subpath.points, cumulativeLengths[subpathIndex], t);
	return sample.start + (sample.end - sample.start) * sample.localT;
}

Vec2 Path2D::getTangentAt(std::size_t subpathIndex, float t) const {
	assert(subpathIndex < subpaths.size());

	const Subpath& subpath = subpaths[subpathIndex];
	if (subpath.points.size() < 2) {
		return Vec2();
	}

	ensureCumulativeLengths();

	SubpathSample sample = sampleSubpathAt(subpath.points, cumulativeLengths[subpathIndex], t);
	return segmentUnitDirection(subpath.points, sample.segmentIndex);
}

void Path2D::ensureCumulativeLengths() const {
	if (!cumulativeLengthsDirty) {
		/* Catches a mutator added later that forgot to raise the flag: the table would otherwise be
		 * read against subpaths it no longer describes, and indexed out of range for one appended
		 * since. Debug-only, like the index asserts above -- the flag itself is the contract. */
		assert(cumulativeLengths.size() == subpaths.size());

		return;
	}

	cumulativeLengths.clear();
	cumulativeLengths.reserve(subpaths.size());
	for (const Subpath& subpath : subpaths) {
		/* A subpath of fewer than 2 points has no segment to measure, and neither sampler reaches
		 * the table for one -- both answer from the points alone. */
		cumulativeLengths.push_back(subpath.points.size() >= 2
				? buildCumulativeLengths(subpath.points, subpath.closed)
				: std::vector<float>());
	}

	cumulativeLengthsDirty = false;
}

} /* namespace gl2d */
