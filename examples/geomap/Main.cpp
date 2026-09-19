#include "gl2d/Gl2d.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

/*
 * Loads four Natural Earth GeoJSON layers -- land, country borders, lakes and rivers -- panned and
 * zoomed through a gl2d::View: left-drag to pan, mouse wheel to zoom toward the cursor. An FPS
 * counter, drawn through the window's default view so it stays fixed on screen regardless of the
 * map's own pan/zoom, overlays the top-left corner.
 *
 * Land and lakes are filled (green land against a blue ocean clear color -- lakes fill with the
 * same ocean color, so they read as water cut out of the land), via
 * gl2d::triangulatePolygonWithHoles -- exposed from Canvas's own fill path for exactly this: a
 * large, static polygon triangulated once at load time into a persistent PrimitiveArray, rather
 * than rebuilt from a Path2D on every fill() call. Country borders and rivers stay outline-only
 * PrimitiveArrays of Lines segments, the same approach every layer used before fill support existed
 * (see loadLineLayer). A GeoJSON ring's coordinate list repeats its first point as its last;
 * loadLineLayer's appendRing relies on that to close its loop with no special-cased final segment,
 * while the fill path (simplifyRing) drops that duplicate explicitly, since
 * triangulatePolygonWithHoles already treats its input as closed.
 *
 * Longitude/latitude map directly to world X/Y (equirectangular, no projection math beyond a sign
 * flip): world Y is negated latitude, since gl2d's View has Y growing downward but latitude grows
 * northward -- without the flip the map would render upside down.
 */

namespace {

constexpr int WINDOW_WIDTH = 1280;
constexpr int WINDOW_HEIGHT = 800;

constexpr float INITIAL_VIEW_WIDTH_DEGREES = 360.0f;
/* A view this narrow is ~550m of longitude at the equator -- small enough to fill the screen with
 * just a minor islet (Natural Earth's smallest resolved features), not just a whole small country.
 * The old 0.5-degree floor (~55km) was close to Mauritius's own size and larger than most islets,
 * so zoom bottomed out while they still only covered a fraction of the screen. */
constexpr float MIN_VIEW_WIDTH_DEGREES = 0.005f;
constexpr float MAX_VIEW_WIDTH_DEGREES = 400.0f;
constexpr float ZOOM_FACTOR_PER_SCROLL_STEP = 1.1f;

/* Ear clipping (triangulatePolygonWithHoles) is O(ring size squared) in the worst case: land's
 * biggest ring alone (the Eurasia/Africa landmass) is 80000+ points, which would never finish. In
 * degrees, ~11km at the equator -- coarse enough to collapse that ring below 4000 points (fast to
 * triangulate), invisible at continent scale. See simplifyRing's doc comment for why this has to be
 * a proper simplification (Douglas-Peucker) rather than blindly dropping every Nth point, and
 * SIMPLIFY_RING_POINT_THRESHOLD for why it's only applied to the handful of rings actually big
 * enough to need it -- applying it indiscriminately would flatten a small island (Mauritius, one of
 * New Caledonia's outer islets) into a crude polygon a fraction of its own size, since a tolerance
 * this coarse can exceed such an island's entire extent. */
constexpr float FILL_SIMPLIFY_TOLERANCE_DEGREES = 0.1f;

/* Below this point count, a ring triangulates directly at full fidelity -- ear clipping's O(n^2)
 * cost is trivial there (a few million operations at worst), and every real island in these
 * datasets falls well under it (New Caledonia's Grande Terre, the largest, is 682 points; Mauritius
 * is 83). Only ~15 rings across all four layers exceed it, the continent-scale landmasses this
 * example actually needs FILL_SIMPLIFY_TOLERANCE_DEGREES for. */
constexpr std::size_t SIMPLIFY_RING_POINT_THRESHOLD = 2000;

constexpr gl2d::Color OCEAN_COLOR(28, 86, 138);
constexpr gl2d::Color LAND_COLOR(84, 138, 72);
constexpr gl2d::Color BORDER_COLOR(235, 235, 235, 210);
constexpr gl2d::Color RIVER_COLOR(90, 165, 225, 200);

constexpr gl2d::Color HUD_BACKGROUND_COLOR(0, 0, 0, 150);
constexpr gl2d::Color HUD_TEXT_COLOR(255, 255, 255);
constexpr float HUD_CHARACTER_SIZE = 20.0f;
constexpr float HUD_MARGIN = 10.0f;
constexpr float HUD_UPDATE_INTERVAL_SECONDS = 0.5f;

/**
 * Projects a longitude/latitude pair (in degrees) to gl2d world coordinates -- see the file-level
 * comment for why latitude is negated.
 */
gl2d::Vec2 project(double longitude, double latitude) {
	return gl2d::Vec2(static_cast<float>(longitude), static_cast<float>(-latitude));
}

/**
 * Appends one coordinate ring (a LineString's points, or one ring of a Polygon) to `lines` as a
 * run of Lines segments (consecutive-point pairs), so a PrimitiveType::Lines array can hold any
 * number of independent rings without them joining into one another the way a single LineStrip
 * would.
 */
void appendRing(gl2d::PrimitiveArray& lines, const nlohmann::json& ring, const gl2d::Color& color) {
	for (std::size_t i = 0; i + 1 < ring.size(); ++i) {
		const nlohmann::json& a = ring[i];
		const nlohmann::json& b = ring[i + 1];
		lines.append(gl2d::Vertex(project(a[0].get<double>(), a[1].get<double>()), color));
		lines.append(gl2d::Vertex(project(b[0].get<double>(), b[1].get<double>()), color));
	}
}

/**
 * Loads every feature's geometry from a GeoJSON FeatureCollection into one outline-only
 * PrimitiveArray of Lines, one color for the whole layer. Handles LineString/MultiLineString
 * (rivers) and Polygon/MultiPolygon (country borders -- each ring, exterior or hole, drawn as its
 * own closed loop).
 */
std::optional<gl2d::PrimitiveArray> loadLineLayer(const char* path, const gl2d::Color& color) {
	std::ifstream file(path);
	if (!file) {
		std::cerr << "Failed to open " << path << "\n";
		return std::nullopt;
	}

	nlohmann::json root;
	try {
		file >> root;
	} catch (const nlohmann::json::exception& e) {
		std::cerr << "Failed to parse " << path << ": " << e.what() << "\n";
		return std::nullopt;
	}

	gl2d::PrimitiveArray lines(gl2d::PrimitiveType::Lines);
	for (const nlohmann::json& feature : root.at("features")) {
		auto geometryIt = feature.find("geometry");
		if (geometryIt == feature.end() || geometryIt->is_null()) {
			continue;
		}

		const nlohmann::json& geometry = *geometryIt;
		const std::string& type = geometry.at("type").get_ref<const std::string&>();
		const nlohmann::json& coordinates = geometry.at("coordinates");
		if (type == "LineString") {
			appendRing(lines, coordinates, color);
		} else if (type == "MultiLineString") {
			for (const nlohmann::json& part : coordinates) {
				appendRing(lines, part, color);
			}
		} else if (type == "Polygon") {
			for (const nlohmann::json& ring : coordinates) {
				appendRing(lines, ring, color);
			}
		} else if (type == "MultiPolygon") {
			for (const nlohmann::json& polygon : coordinates) {
				for (const nlohmann::json& ring : polygon) {
					appendRing(lines, ring, color);
				}
			}
		}
	}

	return lines;
}

/**
 * Squared perpendicular distance from `point` to the infinite line through `a`/`b` -- squared so
 * douglasPeucker can compare against a squared tolerance without a sqrt per point.
 */
float perpendicularDistanceSquared(const gl2d::Vec2& point, const gl2d::Vec2& a, const gl2d::Vec2& b) {
	gl2d::Vec2 ab = b - a;
	float abLengthSquared = ab.x * ab.x + ab.y * ab.y;
	if (abLengthSquared < 1e-12f) {
		gl2d::Vec2 diff = point - a;
		return diff.x * diff.x + diff.y * diff.y;
	}

	gl2d::Vec2 ap = point - a;
	float t = (ap.x * ab.x + ap.y * ab.y) / abLengthSquared;
	gl2d::Vec2 closest = a + ab * t;
	gl2d::Vec2 diff = point - closest;
	return diff.x * diff.x + diff.y * diff.y;
}

/**
 * Simplifies a closed ring by the Douglas-Peucker algorithm: recursively (via an explicit stack,
 * since a ring this large could otherwise recurse tens of thousands of levels deep) keeps only the
 * points that deviate by more than `tolerance` from the straight line spanning the stretch being
 * simplified. Unlike stride-sampling every Nth point, this keeps sharp features (a peninsula, a
 * fjord, the pinch point of a slit-thin bridge some Natural Earth landmasses use to encode two
 * lobes as one ring) regardless of how many smooth, nearly-straight points surround them --
 * stride-sampling can desynchronize the two facing sides of such a slit by picking different
 * points on each, opening it into a visible wedge-shaped gap once triangulated, which is exactly
 * the artifact this replaced.
 */
std::vector<gl2d::Vec2> douglasPeucker(const std::vector<gl2d::Vec2>& points, float tolerance) {
	if (points.size() < 3) {
		return points;
	}

	std::vector<bool> keep(points.size(), false);
	keep.front() = true;
	keep.back() = true;

	float toleranceSquared = tolerance * tolerance;
	std::vector<std::pair<std::size_t, std::size_t>> stack;
	stack.emplace_back(0, points.size() - 1);
	while (!stack.empty()) {
		auto [first, last] = stack.back();
		stack.pop_back();
		if (last <= first + 1) {
			continue;
		}

		float maxDistanceSquared = 0.0f;
		std::size_t farthest = first;
		for (std::size_t i = first + 1; i < last; ++i) {
			float distanceSquared = perpendicularDistanceSquared(points[i], points[first], points[last]);
			if (distanceSquared > maxDistanceSquared) {
				maxDistanceSquared = distanceSquared;
				farthest = i;
			}
		}

		if (maxDistanceSquared > toleranceSquared) {
			keep[farthest] = true;
			stack.emplace_back(first, farthest);
			stack.emplace_back(farthest, last);
		}
	}

	std::vector<gl2d::Vec2> simplified;
	simplified.reserve(points.size());
	for (std::size_t i = 0; i < points.size(); ++i) {
		if (keep[i]) {
			simplified.push_back(points[i]);
		}
	}

	return simplified;
}

/**
 * Tells whether `a`, `b`, `c` turn counter-clockwise -- the standard building block for a proper
 * segment-intersection test (`findCrossing`).
 */
bool isCounterClockwise(const gl2d::Vec2& a, const gl2d::Vec2& b, const gl2d::Vec2& c) {
	return (c.y - a.y) * (b.x - a.x) > (b.y - a.y) * (c.x - a.x);
}

/**
 * Finds the first pair of non-adjacent edges in a closed ring that properly cross, if any --
 * O(ring size squared), same cost class as ear clipping itself, so only affordable at the point
 * sizes douglasPeucker already reduces a ring to.
 */
bool findCrossing(const std::vector<gl2d::Vec2>& points, std::size_t& outI, std::size_t& outJ) {
	std::size_t n = points.size();
	for (std::size_t i = 0; i < n; ++i) {
		const gl2d::Vec2& a = points[i];
		const gl2d::Vec2& b = points[(i + 1) % n];
		for (std::size_t j = i + 2; j < n; ++j) {
			if (i == 0 && j == n - 1) {
				continue; /* adjacent through the wraparound, not a real crossing candidate */
			}

			const gl2d::Vec2& c = points[j];
			const gl2d::Vec2& d = points[(j + 1) % n];
			if (isCounterClockwise(a, c, d) != isCounterClockwise(b, c, d)
					&& isCounterClockwise(a, b, c) != isCounterClockwise(a, b, d)) {
				outI = i;
				outJ = j;
				return true;
			}
		}
	}

	return false;
}

/**
 * Repairs a ring that douglasPeucker left self-intersecting -- unavoidable for a coastline dense
 * enough (a river delta, a knot of barrier islands) that simplifying two nearby but unrelated
 * stretches independently can, on rare occasion, cross them. Repeatedly finds one crossing pair of
 * edges (Pi,Pi+1)/(Pj,Pj+1) and reverses the point run between them, the standard "2-opt" move: the
 * edges become (Pi,Pj)/(Pi+1,Pj+1), which cannot cross each other, and the ring's total perimeter
 * strictly shortens every time, so this is guaranteed to terminate. MAX_UNCROSS_ITERATIONS is a
 * safety net matching triangulatePolygonWithHoles's own stall bailout -- never hit on this example's
 * actual data (a few dozen crossings at most on the largest rings), but never allowed to hang if
 * some future input needs more passes than that.
 */
void removeSelfIntersections(std::vector<gl2d::Vec2>& points) {
	constexpr int MAX_UNCROSS_ITERATIONS = 150;

	std::size_t i = 0;
	std::size_t j = 0;
	for (int iteration = 0; iteration < MAX_UNCROSS_ITERATIONS && findCrossing(points, i, j); ++iteration) {
		std::reverse(points.begin() + static_cast<std::ptrdiff_t>(i + 1),
				points.begin() + static_cast<std::ptrdiff_t>(j + 1));
	}
}

/**
 * Projects one GeoJSON ring into world-space points for triangulatePolygonWithHoles: drops the
 * duplicated closing point (the function already treats its input as closed). Only simplifies past
 * SIMPLIFY_RING_POINT_THRESHOLD -- see its doc comment for why leaving every smaller ring (in
 * practice, every real island) untouched matters for shape fidelity, not just speed.
 */
std::vector<gl2d::Vec2> simplifyRing(const nlohmann::json& ring) {
	if (ring.size() < 2) {
		return {};
	}
	std::size_t usable = ring.size() - 1;

	std::vector<gl2d::Vec2> points;
	points.reserve(usable);
	for (std::size_t i = 0; i < usable; ++i) {
		const nlohmann::json& point = ring[i];
		points.push_back(project(point[0].get<double>(), point[1].get<double>()));
	}

	if (points.size() <= SIMPLIFY_RING_POINT_THRESHOLD) {
		return points;
	}

	std::vector<gl2d::Vec2> simplified = douglasPeucker(points, FILL_SIMPLIFY_TOLERANCE_DEGREES);
	removeSelfIntersections(simplified);
	return simplified;
}

/**
 * Triangulates one Polygon's rings (`rings[0]` the exterior, any further ring a hole) and appends
 * the result to `triangles`, flat-colored. A polygon whose exterior collapses under simplifyRing to
 * fewer than 3 points (degenerate at this scale) is skipped, matching
 * triangulatePolygonWithHoles's own empty-result convention.
 */
void appendFillPolygon(gl2d::PrimitiveArray& triangles, const nlohmann::json& rings, const gl2d::Color& color) {
	if (rings.empty()) {
		return;
	}

	std::vector<gl2d::Vec2> outer = simplifyRing(rings[0]);
	if (outer.size() < 3) {
		return;
	}

	std::vector<std::vector<gl2d::Vec2>> holeStorage;
	for (std::size_t i = 1; i < rings.size(); ++i) {
		std::vector<gl2d::Vec2> hole = simplifyRing(rings[i]);
		if (hole.size() >= 3) {
			holeStorage.push_back(std::move(hole));
		}
	}

	std::vector<const std::vector<gl2d::Vec2>*> holes;
	holes.reserve(holeStorage.size());
	for (const std::vector<gl2d::Vec2>& hole : holeStorage) {
		holes.push_back(&hole);
	}

	for (const gl2d::Vec2& corner : gl2d::triangulatePolygonWithHoles(outer, holes)) {
		triangles.append(gl2d::Vertex(corner, color));
	}
}

/**
 * Loads every Polygon/MultiPolygon feature from a GeoJSON FeatureCollection into one filled
 * PrimitiveArray of Triangles, one flat color for the whole layer -- built once here rather than
 * per frame, since triangulatePolygonWithHoles is too costly to redo every draw (see
 * FILL_SIMPLIFY_TOLERANCE_DEGREES).
 */
std::optional<gl2d::PrimitiveArray> loadFillLayer(const char* path, const gl2d::Color& color) {
	std::ifstream file(path);
	if (!file) {
		std::cerr << "Failed to open " << path << "\n";
		return std::nullopt;
	}

	nlohmann::json root;
	try {
		file >> root;
	} catch (const nlohmann::json::exception& e) {
		std::cerr << "Failed to parse " << path << ": " << e.what() << "\n";
		return std::nullopt;
	}

	gl2d::PrimitiveArray triangles(gl2d::PrimitiveType::Triangles);
	for (const nlohmann::json& feature : root.at("features")) {
		auto geometryIt = feature.find("geometry");
		if (geometryIt == feature.end() || geometryIt->is_null()) {
			continue;
		}

		const nlohmann::json& geometry = *geometryIt;
		const std::string& type = geometry.at("type").get_ref<const std::string&>();
		const nlohmann::json& coordinates = geometry.at("coordinates");
		if (type == "Polygon") {
			appendFillPolygon(triangles, coordinates, color);
		} else if (type == "MultiPolygon") {
			for (const nlohmann::json& polygon : coordinates) {
				appendFillPolygon(triangles, polygon, color);
			}
		}
	}

	return triangles;
}

} /* namespace */

int main() {
	std::cout << "Loading land...\n";
	std::optional<gl2d::PrimitiveArray> land = loadFillLayer("assets/ne_10m_land.geojson", LAND_COLOR);
	std::cout << "Loading lakes...\n";
	std::optional<gl2d::PrimitiveArray> lakes = loadFillLayer("assets/ne_10m_lakes.geojson", OCEAN_COLOR);
	std::cout << "Loading country borders...\n";
	std::optional<gl2d::PrimitiveArray> countries = loadLineLayer("assets/ne_10m_admin_0_countries.geojson",
			BORDER_COLOR);
	std::cout << "Loading rivers...\n";
	std::optional<gl2d::PrimitiveArray> rivers = loadLineLayer("assets/ne_10m_rivers_lake_centerlines.geojson",
			RIVER_COLOR);
	if (!land || !lakes || !countries || !rivers) {
		return EXIT_FAILURE;
	}
	std::cout << "All layers loaded, opening window...\n";

	gl2d::WindowProps windowProps("gl2d geomap - Natural Earth", WINDOW_WIDTH, WINDOW_HEIGHT);
	gl2d::RenderWindow window(windowProps);

	gl2d::View view;
	view.setCenter(gl2d::Vec2(0.0f, 0.0f));
	float aspect = static_cast<float>(WINDOW_HEIGHT) / static_cast<float>(WINDOW_WIDTH);
	view.setSize(gl2d::Vec2(INITIAL_VIEW_WIDTH_DEGREES, INITIAL_VIEW_WIDTH_DEGREES * aspect));
	window.setView(view);

	auto hudFont = std::make_shared<gl2d::Font>("assets/Roboto-Regular.ttf");
	gl2d::Text fpsText(hudFont, "FPS: --", HUD_CHARACTER_SIZE);
	fpsText.setColor(HUD_TEXT_COLOR);
	fpsText.setPosition(gl2d::Vec2(HUD_MARGIN * 2.0f, HUD_MARGIN));

	gl2d::RectangleShape hudBackground;
	hudBackground.setColor(HUD_BACKGROUND_COLOR);

	gl2d::Clock frameClock;
	float hudAccumulatedTime = 0.0f;
	int hudFrameCount = 0;

	bool panning = false;
	gl2d::Vec2 lastMousePixel;

	while (!window.shouldClose()) {
		while (std::optional<gl2d::Event> event = window.pollEvent()) {
			if (event->is<gl2d::Event::Closed>()) {
				window.close();
			} else if (const auto* key = event->getIf<gl2d::Event::KeyPressed>()) {
				if (key->code == gl2d::Keyboard::Key::Escape) {
					window.close();
				}
			} else if (const auto* resized = event->getIf<gl2d::Event::Resized>()) {
				/* Keep the horizontal extent (degrees of longitude visible) fixed across a resize
				 * and rederive the vertical one from the new aspect ratio, so the map never stretches. */
				if (resized->width > 0) {
					view.setSize(gl2d::Vec2(view.getSize().x, view.getSize().x
							* static_cast<float>(resized->height) / static_cast<float>(resized->width)));
					window.setView(view);
				}
			} else if (const auto* pressed = event->getIf<gl2d::Event::MouseButtonPressed>()) {
				if (pressed->button == gl2d::Mouse::Button::Left) {
					panning = true;
					lastMousePixel = pressed->position;
				}
			} else if (const auto* released = event->getIf<gl2d::Event::MouseButtonReleased>()) {
				if (released->button == gl2d::Mouse::Button::Left) {
					panning = false;
				}
			} else if (const auto* moved = event->getIf<gl2d::Event::MouseMoved>()) {
				if (panning) {
					/* Move the view by exactly the world-space delta the cursor moved, so the point
					 * under the cursor stays under the cursor -- correct at any zoom level, since
					 * mapPixelToCoords already accounts for the view's current size. */
					gl2d::Vec2 worldBefore = window.mapPixelToCoords(lastMousePixel);
					gl2d::Vec2 worldAfter = window.mapPixelToCoords(moved->position);
					view.setCenter(view.getCenter() + (worldBefore - worldAfter));
					window.setView(view);
				}
				lastMousePixel = moved->position;
			} else if (const auto* scrolled = event->getIf<gl2d::Event::MouseWheelScrolled>()) {
				gl2d::Vec2 anchor = window.mapPixelToCoords(scrolled->position);
				float rawFactor = std::pow(ZOOM_FACTOR_PER_SCROLL_STEP, -scrolled->deltaY);
				float clampedWidth = std::clamp(view.getSize().x * rawFactor, MIN_VIEW_WIDTH_DEGREES,
						MAX_VIEW_WIDTH_DEGREES);
				float factor = clampedWidth / view.getSize().x;

				/* Scaling the (center - anchor) offset by the same factor as the size keeps the
				 * world point under the cursor fixed on screen -- see the file-level comment for
				 * the pan formula this mirrors. */
				view.setCenter(anchor + (view.getCenter() - anchor) * factor);
				view.setSize(view.getSize() * factor);
				window.setView(view);
			}
		}

		/* Updated on a fixed interval rather than every frame -- an instantaneous 1/dt reading
		 * jitters too much frame to frame to be readable. */
		hudAccumulatedTime += frameClock.restart().asSeconds();
		++hudFrameCount;
		if (hudAccumulatedTime >= HUD_UPDATE_INTERVAL_SECONDS) {
			float fps = static_cast<float>(hudFrameCount) / hudAccumulatedTime;
			fpsText.setString("FPS: " + std::to_string(static_cast<int>(std::lround(fps))));
			hudAccumulatedTime = 0.0f;
			hudFrameCount = 0;
		}

		window.clear(OCEAN_COLOR);
		window.setView(view);
		window.draw(*land);
		window.draw(*lakes);
		window.draw(*countries);
		window.draw(*rivers);

		/* Switched to the default (pixel-space, window-follows-resize) view so the HUD stays fixed
		 * on screen regardless of the map's own pan/zoom. */
		window.setView(window.getDefaultView());
		gl2d::Vec2 hudSize = fpsText.getLocalBounds().getSize() + gl2d::Vec2(HUD_MARGIN * 3.0f, HUD_MARGIN * 2.0f);
		hudBackground.setPosition(gl2d::Vec2(HUD_MARGIN * 0.5f, HUD_MARGIN * 0.5f));
		hudBackground.setSize(hudSize);
		window.draw(hudBackground);
		window.draw(fpsText);

		/* Restored immediately, rather than leaving the default view active until the next frame's
		 * draw section resets it: mapPixelToCoords (used by the pan/zoom handlers above) reads
		 * whichever view is *currently* active, and the event loop runs before that reset -- so a
		 * scroll or drag processed at the top of the next frame would otherwise anchor itself
		 * against this pixel-space default view instead of the map's actual view, computing a wrong
		 * world position and making the map jump under the cursor instead of staying put. */
		window.setView(view);

		window.display();
	}

	return 0;
}
