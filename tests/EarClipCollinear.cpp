/* triangulatePolygonWithHoles must not clip an ear when a ring vertex lies exactly on its boundary.
 *
 * The ear-blocking scan used a strict "inside the triangle" test, so a vertex exactly on the ear's diagonal
 * (the edge between its two outer corners) did not block it. Clipping that ear leaves the vertex on an edge
 * of the remaining ring, and later ears overlap the triangles already emitted: one triangle comes out with
 * the wrong winding and the triangle areas add up to more than the polygon's. Found on a coastline with
 * nearly collinear points (a thin triangle of double alpha across BGSS, Greenland), reproduced here on a
 * six-point polygon whose vertices (5, 1), (3, 3) and (1, 5) are collinear.
 *
 * Also checks the case the strict test had been introduced for: the duplicate that spliceBridge plants at
 * the same coordinates as a bridge endpoint must still not block ears (a square with a centered square
 * hole, and a circle with two holes, both fill their exact area).
 *
 * No GL context needed. */
#include "gl2d/Canvas.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

using gl2d::Vec2;

static int fails = 0;
static void check(const char* what, bool ok) {
	std::printf("  %-78s %s\n", what, ok ? "OK" : "FAIL");
	if (!ok) ++fails;
}

static double cross2(const Vec2& a, const Vec2& b, const Vec2& c) {
	return static_cast<double>(b.x - a.x) * (c.y - a.y) - static_cast<double>(c.x - a.x) * (b.y - a.y);
}

static double polygonArea(const std::vector<Vec2>& ring) {
	double twice = 0.0;
	for (std::size_t i = 0; i < ring.size(); ++i) {
		const Vec2& a = ring[i];
		const Vec2& b = ring[(i + 1) % ring.size()];
		twice += static_cast<double>(a.x) * b.y - static_cast<double>(b.x) * a.y;
	}
	return std::fabs(twice) / 2.0;
}

static double trianglesArea(const std::vector<Vec2>& t) {
	double sum = 0.0;
	for (std::size_t i = 0; i + 2 < t.size(); i += 3) {
		sum += std::fabs(cross2(t[i], t[i + 1], t[i + 2])) / 2.0;
	}
	return sum;
}

/* Triangles whose winding differs from the majority's: a clipped "ear" that was not convex. */
static int flippedTriangles(const std::vector<Vec2>& t) {
	int positive = 0;
	int negative = 0;
	for (std::size_t i = 0; i + 2 < t.size(); i += 3) {
		(cross2(t[i], t[i + 1], t[i + 2]) < 0.0 ? negative : positive)++;
	}
	return std::min(positive, negative);
}

/* Triangles whose centroid lies strictly inside another triangle: overlapping fill. */
static int overlappingTriangles(const std::vector<Vec2>& t) {
	int overlaps = 0;
	for (std::size_t i = 0; i + 2 < t.size(); i += 3) {
		const Vec2 g((t[i].x + t[i + 1].x + t[i + 2].x) / 3.0f, (t[i].y + t[i + 1].y + t[i + 2].y) / 3.0f);
		for (std::size_t j = 0; j + 2 < t.size(); j += 3) {
			if (j == i) continue;
			const double d1 = cross2(t[j], t[j + 1], g);
			const double d2 = cross2(t[j + 1], t[j + 2], g);
			const double d3 = cross2(t[j + 2], t[j], g);
			if ((d1 > 0.0 && d2 > 0.0 && d3 > 0.0) || (d1 < 0.0 && d2 < 0.0 && d3 < 0.0)) {
				++overlaps;
				break;
			}
		}
	}
	return overlaps;
}

static std::vector<Vec2> circle(float cx, float cy, float radius, int points, bool reversed) {
	std::vector<Vec2> ring;
	for (int i = 0; i < points; ++i) {
		const float angle = 2.0f * gl2d::PI * static_cast<float>(i) / static_cast<float>(points);
		ring.push_back(Vec2(cx + radius * std::cos(angle), cy + radius * std::sin(angle)));
	}
	if (reversed) std::reverse(ring.begin(), ring.end());
	return ring;
}

static void checkFill(const char* name, const std::vector<Vec2>& triangles, double expectedArea, std::size_t expectedTriangles) {
	std::printf("%s:\n", name);
	char label[128];
	std::snprintf(label, sizeof label, "%zu triangles", expectedTriangles);
	check(label, triangles.size() / 3 == expectedTriangles);
	check("the triangles add up to the polygon's area (no overlap, no gap)", std::fabs(trianglesArea(triangles) - expectedArea) < 1e-3);
	check("no triangle with the wrong winding", flippedTriangles(triangles) == 0);
	check("no triangle centered inside another", overlappingTriangles(triangles) == 0);
}

int main() {
	/* Counter-clockwise; (5, 1), (3, 3) and (1, 5) are collinear, so (3, 3) sits exactly on a candidate ear's
	 * diagonal, which the strict test let through. */
	const std::vector<Vec2> collinear = {Vec2(3, 0), Vec2(4, 0), Vec2(5, 1), Vec2(5, 4), Vec2(3, 3), Vec2(1, 5)};
	checkFill("vertex on an ear's diagonal", gl2d::triangulatePolygonWithHoles(collinear, {}), polygonArea(collinear), collinear.size() - 2);

	std::vector<Vec2> reversed = collinear;
	std::reverse(reversed.begin(), reversed.end());
	checkFill("same polygon, clockwise", gl2d::triangulatePolygonWithHoles(reversed, {}), polygonArea(reversed), reversed.size() - 2);

	/* Controls: the cases that made the original test strict must still triangulate completely. */
	const std::vector<Vec2> outer = {Vec2(0, 0), Vec2(100, 0), Vec2(100, 100), Vec2(0, 100)};
	const std::vector<Vec2> hole = {Vec2(40, 40), Vec2(60, 40), Vec2(60, 60), Vec2(40, 60)};
	const std::vector<const std::vector<Vec2>*> oneHole = {&hole};
	const std::vector<Vec2> square = gl2d::triangulatePolygonWithHoles(outer, oneHole);
	std::printf("square with a centered square hole:\n");
	check("the triangles add up to the square minus the hole", std::fabs(trianglesArea(square) - (polygonArea(outer) - polygonArea(hole))) < 1e-3);
	check("no triangle centered inside another", overlappingTriangles(square) == 0);

	const std::vector<Vec2> disc = circle(120, 120, 78, 90, false);
	const std::vector<Vec2> holeA = circle(156, 120, 20, 90, true);
	const std::vector<Vec2> holeB = circle(84, 120, 20, 90, true);
	const std::vector<const std::vector<Vec2>*> twoHoles = {&holeA, &holeB};
	const std::vector<Vec2> ring = gl2d::triangulatePolygonWithHoles(disc, twoHoles);
	std::printf("circle with two holes level with its start point:\n");
	check("the triangles add up to the disc minus both holes",
			std::fabs(trianglesArea(ring) - (polygonArea(disc) - polygonArea(holeA) - polygonArea(holeB))) < 1e-1);
	check("no triangle centered inside another", overlappingTriangles(ring) == 0);

	std::printf(fails == 0 ? "PASS\n" : "FAIL (%d)\n", fails);
	return fails == 0 ? 0 : 1;
}
