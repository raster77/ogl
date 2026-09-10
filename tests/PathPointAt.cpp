#include "gl2d/Math.hpp"
#include "gl2d/Path2D.hpp"

#include <cmath>
#include <cstdio>
#include <vector>

int main() {
	int bad = 0;

	/* Open subpath with two unequal-length segments: (0,0)->(30,0) is 30 units, (30,0)->(30,10) is
	 * 10 units, total 40. t is arc-length, not point-index, so it must not split 50/50 between the
	 * two segments. */
	{
		gl2d::Path2D path;
		path.moveTo(0.0f, 0.0f);
		path.lineTo(30.0f, 0.0f);
		path.lineTo(30.0f, 10.0f);

		gl2d::Vec2 start = path.getPointAt(0, 0.0f);
		if (std::fabs(start.x) > 1e-4f || std::fabs(start.y) > 1e-4f) {
			std::printf("FAIL: getPointAt(0) should be the first point (got %f, %f)\n", start.x, start.y);
			++bad;
		}

		gl2d::Vec2 end = path.getPointAt(0, 1.0f);
		if (std::fabs(end.x - 30.0f) > 1e-4f || std::fabs(end.y - 10.0f) > 1e-4f) {
			std::printf("FAIL: getPointAt(1) should be the last point (got %f, %f)\n", end.x, end.y);
			++bad;
		}

		/* Halfway by arc length (distance 20 of 40) is still inside the first (30-unit) segment. */
		gl2d::Vec2 mid = path.getPointAt(0, 0.5f);
		if (std::fabs(mid.x - 20.0f) > 1e-4f || std::fabs(mid.y) > 1e-4f) {
			std::printf("FAIL: getPointAt(0.5) should be 20 units into the first segment (got %f, %f)\n",
					mid.x, mid.y);
			++bad;
		}

		/* t=0.1 (distance 4) sits in the horizontal segment: tangent should point along +X. */
		gl2d::Vec2 earlyTangent = path.getTangentAt(0, 0.1f);
		if (std::fabs(earlyTangent.x - 1.0f) > 1e-4f || std::fabs(earlyTangent.y) > 1e-4f) {
			std::printf("FAIL: tangent at t=0.1 should be (1, 0) (got %f, %f)\n", earlyTangent.x,
					earlyTangent.y);
			++bad;
		}

		/* t=0.9 (distance 36) is past the first segment's 30 units, into the vertical one: tangent
		 * should point along +Y. */
		gl2d::Vec2 lateTangent = path.getTangentAt(0, 0.9f);
		if (std::fabs(lateTangent.x) > 1e-4f || std::fabs(lateTangent.y - 1.0f) > 1e-4f) {
			std::printf("FAIL: tangent at t=0.9 should be (0, 1) (got %f, %f)\n", lateTangent.x,
					lateTangent.y);
			++bad;
		}

		/* t is clamped, matching every other float setter/parameter in this class. */
		gl2d::Vec2 clampedLow = path.getPointAt(0, -1.0f);
		gl2d::Vec2 clampedHigh = path.getPointAt(0, 2.0f);
		if (std::fabs(clampedLow.x) > 1e-4f || std::fabs(clampedLow.y) > 1e-4f
				|| std::fabs(clampedHigh.x - 30.0f) > 1e-4f || std::fabs(clampedHigh.y - 10.0f) > 1e-4f) {
			std::printf("FAIL: getPointAt should clamp t to [0, 1] (got low %f,%f high %f,%f)\n",
					clampedLow.x, clampedLow.y, clampedHigh.x, clampedHigh.y);
			++bad;
		}

		/* A NaN t is part of that clamp: std::clamp would hand it straight back (every comparison
		 * against a NaN being false) and it would come out as a NaN position, i.e. a shape silently
		 * gone from the screen rather than one that visibly didn't move. */
		gl2d::Vec2 notANumber = path.getPointAt(0, NAN);
		gl2d::Vec2 notANumberTangent = path.getTangentAt(0, NAN);
		/* Negated <= rather than >, so that a NaN result -- which fails *every* comparison, the > of
		 * the checks above included -- fails this check instead of slipping through it. */
		if (!(std::fabs(notANumber.x) <= 1e-4f) || !(std::fabs(notANumber.y) <= 1e-4f)
				|| !(std::fabs(notANumberTangent.x - 1.0f) <= 1e-4f)
				|| !(std::fabs(notANumberTangent.y) <= 1e-4f)) {
			std::printf("FAIL: a NaN t should read as 0 (got %f,%f tangent %f,%f)\n", notANumber.x,
					notANumber.y, notANumberTangent.x, notANumberTangent.y);
			++bad;
		}
	}

	/* A closed subpath's implicit closing segment (back to the first point) counts towards arc
	 * length, matching what Canvas::stroke actually draws for it. */
	{
		gl2d::Path2D path;
		path.rect(0.0f, 0.0f, 10.0f, 10.0f);

		/* rect()'s four points, in order, are (0,0), (10,0), (10,10), (0,10); closing back to (0,0)
		 * makes a 40-unit-perimeter loop split into four 10-unit sides. t=7/8 (distance 35) is 5
		 * units into the closing side, i.e. halfway from (0,10) back to (0,0). */
		gl2d::Vec2 onClosingSide = path.getPointAt(0, 7.0f / 8.0f);
		if (std::fabs(onClosingSide.x) > 1e-4f || std::fabs(onClosingSide.y - 5.0f) > 1e-4f) {
			std::printf("FAIL: closed subpath should include its closing segment in arc length "
					"(got %f, %f)\n", onClosingSide.x, onClosingSide.y);
			++bad;
		}
	}

	/* A subpath with a single point (e.g. a bare moveTo, or an empty Subpath's own contents) returns
	 * that point regardless of t, and has no direction to give a tangent. */
	{
		gl2d::Path2D single;
		single.moveTo(3.0f, 4.0f);
		gl2d::Vec2 point = single.getPointAt(0, 0.7f);
		if (std::fabs(point.x - 3.0f) > 1e-4f || std::fabs(point.y - 4.0f) > 1e-4f) {
			std::printf("FAIL: single-point subpath should return that point regardless of t (got "
					"%f, %f)\n", point.x, point.y);
			++bad;
		}

		gl2d::Vec2 tangent = single.getTangentAt(0, 0.7f);
		if (std::fabs(tangent.x) > 1e-4f || std::fabs(tangent.y) > 1e-4f) {
			std::printf("FAIL: single-point subpath's tangent should be the zero vector (got %f, %f)\n",
					tangent.x, tangent.y);
			++bad;
		}
	}

	/* Two consecutive points that coincide have no direction of their own, and moveTo onto the start
	 * point of a following arc -- the idiomatic way to place an arc without a leading connecting
	 * line -- produces exactly that at index 0. The tangent must come from the nearest segment that
	 * does have a direction rather than be the zero vector, which a caller feeding
	 * atan2(tangent.y, tangent.x) into setRotation would read as "no rotation": t = 0 is where every
	 * Tween-driven animation starts, so the shape would face the wrong way on its first frame and
	 * snap on the second. */
	{
		gl2d::Path2D path;
		path.moveTo(100.0f, 0.0f);
		path.arc(0.0f, 0.0f, 100.0f, 0.0f, gl2d::PI, false);

		const std::vector<gl2d::Vec2>& points = path.getSubpaths()[0].points;
		if (gl2d::distance(points[0], points[1]) > 0.0f) {
			std::printf("FAIL: this fixture is meant to duplicate its first point\n");
			++bad;
		}

		gl2d::Vec2 tangent = path.getTangentAt(0, 0.0f);
		gl2d::Vec2 justAfter = path.getTangentAt(0, 0.0001f);
		if (std::fabs(tangent.x - justAfter.x) > 1e-4f || std::fabs(tangent.y - justAfter.y) > 1e-4f) {
			std::printf("FAIL: tangent at t=0 on a duplicated first point should match the one just "
					"after it (got %f,%f vs %f,%f)\n", tangent.x, tangent.y, justAfter.x, justAfter.y);
			++bad;
		}
	}

	/* The symmetric case at the other end: a full-circle arc sealed by closePath() ends on a closing
	 * segment that is pure float noise (sin of a float 2*PI isn't quite 0), too short to change the
	 * running total. Its direction is 90 degrees off the circle's own, so t = 1 must step back over
	 * it rather than land on it -- while a closing segment that carries real length (a rect's fourth
	 * side, covered above) must still be the one t = 1 lands on. */
	{
		gl2d::Path2D path;
		path.arc(0.0f, 0.0f, 100.0f, 0.0f, 2.0f * gl2d::PI, false);
		path.closePath();

		gl2d::Vec2 tangent = path.getTangentAt(0, 1.0f);
		gl2d::Vec2 justBefore = path.getTangentAt(0, 0.999f);
		if (std::fabs(tangent.x - justBefore.x) > 1e-3f || std::fabs(tangent.y - justBefore.y) > 1e-3f) {
			std::printf("FAIL: tangent at t=1 on a closed full circle should match the one just "
					"before it (got %f,%f vs %f,%f)\n", tangent.x, tangent.y, justBefore.x, justBefore.y);
			++bad;
		}
	}

	/* The arc-length table is cached across calls, so a mutator has to invalidate it: sampling
	 * before extending the path must not pin the old length. */
	{
		gl2d::Path2D path;
		path.moveTo(0.0f, 0.0f);
		path.lineTo(10.0f, 0.0f);
		path.getPointAt(0, 1.0f);

		path.lineTo(10.0f, 90.0f);
		gl2d::Vec2 end = path.getPointAt(0, 1.0f);
		gl2d::Vec2 tenth = path.getPointAt(0, 0.1f);
		if (std::fabs(end.x - 10.0f) > 1e-4f || std::fabs(end.y - 90.0f) > 1e-4f
				|| std::fabs(tenth.x - 10.0f) > 1e-4f || std::fabs(tenth.y) > 1e-4f) {
			std::printf("FAIL: sampling after a lineTo should see the extended path (got end %f,%f "
					"tenth %f,%f)\n", end.x, end.y, tenth.x, tenth.y);
			++bad;
		}

		path.beginPath();
		path.moveTo(1.0f, 2.0f);
		path.lineTo(3.0f, 4.0f);
		gl2d::Vec2 rebuilt = path.getPointAt(0, 1.0f);
		if (std::fabs(rebuilt.x - 3.0f) > 1e-4f || std::fabs(rebuilt.y - 4.0f) > 1e-4f) {
			std::printf("FAIL: sampling after beginPath should see the new path (got %f, %f)\n",
					rebuilt.x, rebuilt.y);
			++bad;
		}
	}

	std::printf("%s\n", bad == 0 ? "PASS: Path2D::getPointAt/getTangentAt" : "FAIL");
	return bad == 0 ? 0 : 1;
}
