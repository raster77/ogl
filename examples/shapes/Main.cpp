#include "gl2d/Gl2d.hpp"

#include <cmath>
#include <cstddef>
#include <optional>
#include <vector>

/*
 * Shows every shape gl2d can draw with an outline: RectangleShape and CircleShape (the built-in
 * pair with setOutlineColor/setOutlineThickness) plus ConvexShape -- the general-purpose polygon
 * that covers everything they don't, here built into a triangle and a hexagon. A PrimitiveArray is
 * the only shape left out: it has no consistent notion of "outward" to grow an outline from (see
 * ConvexShape.hpp for how ConvexShape's outline handles that for an arbitrary point count).
 *
 * Laid out as four columns (one per shape) by two rows: no outline on top, outlined on the bottom,
 * so the difference reads left-to-right as well as top-to-bottom. The rectangle, triangle and
 * hexagon all spin, and the outlined circle's thickness pulses, so the outline is visibly tracking
 * the shape's transform and updating live rather than being baked in once.
 *
 * No Text/Font here, deliberately: unlike the sandbox example, this one (like particles/primitives/
 * rendertexture) stays free of the assets/ path dependency a loaded font would need.
 */

namespace {

constexpr float RECT_SIZE = 130.0f;
constexpr float CIRCLE_RADIUS = 65.0f;
constexpr float TRIANGLE_RADIUS = 75.0f;
constexpr float HEXAGON_RADIUS = 68.0f;

constexpr float SPIN_DEGREES_PER_SECOND = 30.0f;
constexpr float OUTLINE_THICKNESS = 6.0f;
constexpr float OUTLINE_THICKNESS_MIN = 2.0f;
constexpr float OUTLINE_THICKNESS_MAX = 14.0f;
constexpr float OUTLINE_PULSE_SPEED = 1.5f;
constexpr float PANEL_MARGIN = 60.0f;

constexpr gl2d::Color OUTLINE_COLOR(230, 230, 230);
constexpr gl2d::Color RECT_COLOR(51, 153, 230);
constexpr gl2d::Color CIRCLE_COLOR(76, 230, 102);
constexpr gl2d::Color TRIANGLE_COLOR(235, 200, 60);
constexpr gl2d::Color HEXAGON_COLOR(230, 90, 230);

/**
 * A soft background panel behind one shape, marking out the grid's cells (one column per shape,
 * "no outline" on top / "with outline" on the bottom) without needing a text label for either axis.
 */
gl2d::RectangleShape makePanel(const gl2d::Vec2& center, float contentSize) {
	gl2d::RectangleShape panel(gl2d::Vec2(contentSize, contentSize) + gl2d::Vec2(PANEL_MARGIN, PANEL_MARGIN));
	panel.setOrigin(panel.getSize() * 0.5f);
	panel.setPosition(center);
	panel.setColor(gl2d::Color(32, 32, 40));
	return panel;
}

/**
 * A regular polygon's corners, centered on the local origin -- ConvexShape's points are given
 * directly rather than derived from a size, so building them this way is how a caller gets a
 * triangle, hexagon, or any other regular polygon out of it (the same construction
 * examples/primitives uses for its spinning pentagon).
 */
std::vector<gl2d::Vec2> regularPolygonPoints(int sides, float radius) {
	std::vector<gl2d::Vec2> points(static_cast<std::size_t>(sides));
	for (int i = 0; i < sides; ++i) {
		float angle =
				gl2d::toRadians(360.0f * static_cast<float>(i) / static_cast<float>(sides) - 90.0f);
		points[static_cast<std::size_t>(i)] = gl2d::Vec2(std::cos(angle), std::sin(angle)) * radius;
	}
	return points;
}

gl2d::ConvexShape makeRegularPolygon(int sides, float radius, const gl2d::Color& fillColor) {
	std::vector<gl2d::Vec2> corners = regularPolygonPoints(sides, radius);

	gl2d::ConvexShape shape(corners.size());
	for (std::size_t i = 0; i < corners.size(); ++i) {
		shape.setPoint(i, corners[i]);
	}
	shape.setColor(fillColor);

	return shape;
}

} /* namespace */

int main() {
	gl2d::WindowProps windowProps("gl2d shapes", 1280, 720);
	gl2d::RenderWindow window(windowProps);

	gl2d::Vec2 windowSize(static_cast<float>(window.getWidth()), static_cast<float>(window.getHeight()));

	float rectX = windowSize.x * 0.12f;
	float circleX = windowSize.x * 0.38f;
	float triangleX = windowSize.x * 0.64f;
	float hexagonX = windowSize.x * 0.90f;
	float noOutlineY = windowSize.y * 0.30f;
	float outlineY = windowSize.y * 0.74f;

	gl2d::RectangleShape rectPanelNoOutline = makePanel(gl2d::Vec2(rectX, noOutlineY), RECT_SIZE);
	gl2d::RectangleShape rectPanelOutline = makePanel(gl2d::Vec2(rectX, outlineY), RECT_SIZE);
	gl2d::RectangleShape circlePanelNoOutline = makePanel(gl2d::Vec2(circleX, noOutlineY), CIRCLE_RADIUS * 2.0f);
	gl2d::RectangleShape circlePanelOutline = makePanel(gl2d::Vec2(circleX, outlineY), CIRCLE_RADIUS * 2.0f);
	gl2d::RectangleShape trianglePanelNoOutline =
			makePanel(gl2d::Vec2(triangleX, noOutlineY), TRIANGLE_RADIUS * 2.0f);
	gl2d::RectangleShape trianglePanelOutline = makePanel(gl2d::Vec2(triangleX, outlineY), TRIANGLE_RADIUS * 2.0f);
	gl2d::RectangleShape hexagonPanelNoOutline = makePanel(gl2d::Vec2(hexagonX, noOutlineY), HEXAGON_RADIUS * 2.0f);
	gl2d::RectangleShape hexagonPanelOutline = makePanel(gl2d::Vec2(hexagonX, outlineY), HEXAGON_RADIUS * 2.0f);

	gl2d::RectangleShape rectNoOutline(gl2d::Vec2(RECT_SIZE, RECT_SIZE));
	rectNoOutline.setOrigin(gl2d::Vec2(RECT_SIZE, RECT_SIZE) * 0.5f);
	rectNoOutline.setPosition(gl2d::Vec2(rectX, noOutlineY));
	rectNoOutline.setColor(RECT_COLOR);

	gl2d::RectangleShape rectOutline(gl2d::Vec2(RECT_SIZE, RECT_SIZE));
	rectOutline.setOrigin(gl2d::Vec2(RECT_SIZE, RECT_SIZE) * 0.5f);
	rectOutline.setPosition(gl2d::Vec2(rectX, outlineY));
	rectOutline.setColor(RECT_COLOR);
	rectOutline.setOutlineColor(OUTLINE_COLOR);
	rectOutline.setOutlineThickness(OUTLINE_THICKNESS);

	gl2d::CircleShape circleNoOutline(CIRCLE_RADIUS);
	circleNoOutline.setOrigin(gl2d::Vec2(CIRCLE_RADIUS, CIRCLE_RADIUS));
	circleNoOutline.setPosition(gl2d::Vec2(circleX, noOutlineY));
	circleNoOutline.setColor(CIRCLE_COLOR);

	gl2d::CircleShape circleOutline(CIRCLE_RADIUS);
	circleOutline.setOrigin(gl2d::Vec2(CIRCLE_RADIUS, CIRCLE_RADIUS));
	circleOutline.setPosition(gl2d::Vec2(circleX, outlineY));
	circleOutline.setColor(CIRCLE_COLOR);
	circleOutline.setOutlineColor(OUTLINE_COLOR);

	gl2d::ConvexShape triangleNoOutline = makeRegularPolygon(3, TRIANGLE_RADIUS, TRIANGLE_COLOR);
	triangleNoOutline.setPosition(gl2d::Vec2(triangleX, noOutlineY));

	gl2d::ConvexShape triangleOutline = makeRegularPolygon(3, TRIANGLE_RADIUS, TRIANGLE_COLOR);
	triangleOutline.setPosition(gl2d::Vec2(triangleX, outlineY));
	triangleOutline.setOutlineColor(OUTLINE_COLOR);
	triangleOutline.setOutlineThickness(OUTLINE_THICKNESS);

	gl2d::ConvexShape hexagonNoOutline = makeRegularPolygon(6, HEXAGON_RADIUS, HEXAGON_COLOR);
	hexagonNoOutline.setPosition(gl2d::Vec2(hexagonX, noOutlineY));

	gl2d::ConvexShape hexagonOutline = makeRegularPolygon(6, HEXAGON_RADIUS, HEXAGON_COLOR);
	hexagonOutline.setPosition(gl2d::Vec2(hexagonX, outlineY));
	hexagonOutline.setOutlineColor(OUTLINE_COLOR);
	hexagonOutline.setOutlineThickness(OUTLINE_THICKNESS);

	gl2d::Clock frameClock;
	float time = 0.0f;

	while (!window.shouldClose()) {
		while (std::optional<gl2d::Event> event = window.pollEvent()) {
			if (event->is<gl2d::Event::Closed>()) {
				window.close();
			} else if (const auto* key = event->getIf<gl2d::Event::KeyPressed>()) {
				if (key->code == gl2d::Keyboard::Key::Escape) {
					window.close();
				}
			}
		}

		time += frameClock.restart().asSeconds();

		float rotationDegrees = time * SPIN_DEGREES_PER_SECOND;
		rectNoOutline.setRotation(rotationDegrees);
		rectOutline.setRotation(rotationDegrees);
		triangleNoOutline.setRotation(rotationDegrees);
		triangleOutline.setRotation(rotationDegrees);
		hexagonNoOutline.setRotation(-rotationDegrees);
		hexagonOutline.setRotation(-rotationDegrees);

		float pulse = std::sin(time * OUTLINE_PULSE_SPEED) * 0.5f + 0.5f;
		circleOutline.setOutlineThickness(
				OUTLINE_THICKNESS_MIN + pulse * (OUTLINE_THICKNESS_MAX - OUTLINE_THICKNESS_MIN));

		window.clear(gl2d::Color(12, 12, 18));

		window.draw(rectPanelNoOutline);
		window.draw(rectPanelOutline);
		window.draw(circlePanelNoOutline);
		window.draw(circlePanelOutline);
		window.draw(trianglePanelNoOutline);
		window.draw(trianglePanelOutline);
		window.draw(hexagonPanelNoOutline);
		window.draw(hexagonPanelOutline);

		window.draw(rectNoOutline);
		window.draw(rectOutline);
		window.draw(circleNoOutline);
		window.draw(circleOutline);
		window.draw(triangleNoOutline);
		window.draw(triangleOutline);
		window.draw(hexagonNoOutline);
		window.draw(hexagonOutline);

		window.display();
	}

	return 0;
}
