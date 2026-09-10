#include "WorldGrid.hpp"

#include "gl2d/Color.hpp"
#include "gl2d/Math.hpp"
#include "gl2d/RenderWindow.hpp"
#include "gl2d/Vertex.hpp"
#include "gl2d/View.hpp"

#include <algorithm>
#include <cmath>

namespace boids {

namespace {

/** @brief Roughly how many minor divisions the spacing aims to keep across the screen. */
constexpr float TARGET_DIVISIONS = 16.0f;

/** @brief Every this many minor lines, one is drawn brighter, so the eye can count. */
constexpr int MAJOR_EVERY = 5;

const gl2d::Color MINOR_COLOR(30, 36, 48);
const gl2d::Color MAJOR_COLOR(48, 58, 78);
const gl2d::Color BORDER_COLOR(78, 94, 124);

} /* namespace */

WorldGrid::WorldGrid(float worldSize) : worldSize(worldSize) {
}

float WorldGrid::chooseSpacing(float visibleWidth) const {
	float rough = std::max(visibleWidth, 1e-3f) / TARGET_DIVISIONS;

	/* Snap to the 1-2-5 sequence within the right power of ten: the same choice an axis ruler
	 * makes, and the reason the grid never lands on unreadable steps like 3.7 units. */
	float magnitude = std::pow(10.0f, std::floor(std::log10(rough)));
	float normalized = rough / magnitude;
	float multiplier = normalized < 2.0f ? 1.0f : (normalized < 5.0f ? 2.0f : 5.0f);

	return magnitude * multiplier;
}

void WorldGrid::draw(gl2d::RenderWindow& window, const gl2d::View& view) {
	/* Axis-aligned bounds of the view rectangle, which is not axis-aligned once the camera is
	 * rotated: a rotated rectangle's extent along each axis is the sum of both of its sides
	 * projected onto it. */
	float radians = view.getRotation() * (gl2d::PI / 180.0f);
	float absCos = std::fabs(std::cos(radians));
	float absSin = std::fabs(std::sin(radians));
	gl2d::Vec2 center = view.getCenter();
	gl2d::Vec2 size = view.getSize();
	float halfWidth = 0.5f * (size.x * absCos + size.y * absSin);
	float halfHeight = 0.5f * (size.x * absSin + size.y * absCos);

	/* Clipped to the world: the grid describes the world, so it must stop where the world does --
	 * which is also what makes the wrap boundary readable. */
	float minX = std::max(center.x - halfWidth, 0.0f);
	float maxX = std::min(center.x + halfWidth, worldSize);
	float minY = std::max(center.y - halfHeight, 0.0f);
	float maxY = std::min(center.y + halfHeight, worldSize);
	if (minX >= maxX || minY >= maxY) {
		return;
	}

	float spacing = chooseSpacing(2.0f * halfWidth);

	lines.clear();

	/* Vertical lines, then horizontal ones. Each spans the visible part of the world rather than
	 * the whole world, so the vertex count follows the number of divisions on screen and not the
	 * world's size. */
	int firstX = static_cast<int>(std::ceil(minX / spacing));
	int lastX = static_cast<int>(std::floor(maxX / spacing));
	for (int i = firstX; i <= lastX; ++i) {
		float x = static_cast<float>(i) * spacing;
		const gl2d::Color& color = (i % MAJOR_EVERY == 0) ? MAJOR_COLOR : MINOR_COLOR;
		lines.append(gl2d::Vertex(gl2d::Vec2(x, minY), color));
		lines.append(gl2d::Vertex(gl2d::Vec2(x, maxY), color));
	}

	int firstY = static_cast<int>(std::ceil(minY / spacing));
	int lastY = static_cast<int>(std::floor(maxY / spacing));
	for (int i = firstY; i <= lastY; ++i) {
		float y = static_cast<float>(i) * spacing;
		const gl2d::Color& color = (i % MAJOR_EVERY == 0) ? MAJOR_COLOR : MINOR_COLOR;
		lines.append(gl2d::Vertex(gl2d::Vec2(minX, y), color));
		lines.append(gl2d::Vertex(gl2d::Vec2(maxX, y), color));
	}

	/* The world's own edge, brighter than any grid line: it is the one boundary that means
	 * something to the simulation, since a boid crossing it reappears on the far side. Only the
	 * edges actually on screen are emitted. */
	auto appendBorder = [this](gl2d::Vec2 from, gl2d::Vec2 to) {
		lines.append(gl2d::Vertex(from, BORDER_COLOR));
		lines.append(gl2d::Vertex(to, BORDER_COLOR));
	};
	if (center.y - halfHeight <= 0.0f) {
		appendBorder(gl2d::Vec2(minX, 0.0f), gl2d::Vec2(maxX, 0.0f));
	}
	if (center.y + halfHeight >= worldSize) {
		appendBorder(gl2d::Vec2(minX, worldSize), gl2d::Vec2(maxX, worldSize));
	}
	if (center.x - halfWidth <= 0.0f) {
		appendBorder(gl2d::Vec2(0.0f, minY), gl2d::Vec2(0.0f, maxY));
	}
	if (center.x + halfWidth >= worldSize) {
		appendBorder(gl2d::Vec2(worldSize, minY), gl2d::Vec2(worldSize, maxY));
	}

	window.draw(lines);
}

} /* namespace boids */
