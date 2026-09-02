#include "gl2d/Gl2d.hpp"

#include <cmath>
#include <cstddef>
#include <memory>
#include <optional>

/*
 * Five panels demonstrating what Canvas::fill()'s ear-clipping-with-holes triangulator can do that
 * the old fan-from-first-point one couldn't -- see Canvas.hpp's class documentation and canvas.txt
 * for the background, and tests/CanvasApi.cpp for the pixel-level version of the same cases this
 * example draws instead.
 *
 * - Panel 1 (Concave): a five-point star, a plain concave decagon (no self-intersection, no hole --
 *   just non-convex). A fan from the first point would draw straight across the star's notches,
 *   filling them solid; ear clipping doesn't. Spins slowly so every notch sweeps past the eye over
 *   time rather than sitting still at one orientation.
 * - Panels 2-4 (FillRule): the same pair of subpaths -- a square with a smaller square nested
 *   inside it, its half-size pulsing every frame so the hole is visibly recomputed live rather than
 *   baked once -- filled three different ways, exactly the three cases tests/CanvasApi.cpp checks
 *   pixel-by-pixel: NonZero (the default) with the inner square wound the *same* direction as the
 *   outer one (a subpath nested the same way adds fill instead of cutting, so no hole appears);
 *   EvenOdd, same nesting (nesting parity alone cuts a hole, regardless of winding); NonZero with
 *   the inner square wound the *opposite* direction (the real API's usual "donut" idiom -- this is
 *   how a hole is normally authored, and NonZero cuts it same as EvenOdd would). buildSquarePath/
 *   buildSquarePathReversed below are identical shapes, just listed in opposite point order, so the
 *   only thing that differs panel to panel is which one is passed as the hole and which FillRule
 *   fill() is called with.
 * - Panel 5 (multiple holes): one outer circle with *two* circular holes orbiting inside it --
 *   `fill()`'s hole-bridging isn't limited to one hole per outer contour, so both get cut from the
 *   same triangulation. Each hole's arc() is drawn counterclockwise (arc's own `counterclockwise`
 *   parameter, not a transform) specifically to wind opposite to the outer circle's clockwise sweep,
 *   the same "opposite winding" idiom panel 4 uses -- see Canvas::arc's documentation. Each hole
 *   also gets an explicit moveTo() first: arc() only starts a new subpath when the whole path is
 *   still empty, so without it every hole would land as more points appended to the outer circle's
 *   own subpath (connected by a stray implicit segment) rather than as its own separate hole --
 *   exactly the mistake this example's own first draft made, caught by the panel rendering as a
 *   tangled, half-triangulated mess instead of three clean circles.
 *
 * Every panel keeps antialiasing on by default (Space toggles it, like examples/canvasshapes) so a
 * hole's boundary can be seen feathering *inward* rather than outward -- the transparent side of a
 * hole's edge is its interior, the opposite of every other boundary in this engine.
 */

namespace {

constexpr std::size_t PANEL_COUNT = 5;
constexpr float COLUMN_WIDTH = 220.0f;
constexpr int WINDOW_WIDTH = static_cast<int>(COLUMN_WIDTH * static_cast<float>(PANEL_COUNT));
constexpr int WINDOW_HEIGHT = 520;

constexpr float SHAPE_CENTER_Y = 260.0f;
constexpr float PANEL_SIZE = 190.0f;
constexpr float TITLE_Y = 28.0f;
constexpr float SUBTITLE_Y = 54.0f;
constexpr float CAPTION_Y = 400.0f;
constexpr float SUBCAPTION_Y = 428.0f;

constexpr float STAR_OUTER_RADIUS = 78.0f;
constexpr float STAR_INNER_RADIUS = 32.0f;
constexpr int STAR_POINTS = 5;
constexpr float STAR_SPIN_RADIANS_PER_SECOND = 0.45f;

constexpr float SQUARE_HALF_SIZE = 66.0f;
constexpr float HOLE_HALF_SIZE_MIN = 16.0f;
constexpr float HOLE_HALF_SIZE_MAX = 34.0f;
constexpr float HOLE_PULSE_RADIANS_PER_SECOND = 0.9f;
constexpr float NESTED_SPIN_RADIANS_PER_SECOND = 0.3f;

constexpr float MULTI_HOLE_OUTER_RADIUS = 78.0f;
constexpr float MULTI_HOLE_RADIUS = 20.0f;
constexpr float MULTI_HOLE_ORBIT_RADIUS = 36.0f;
constexpr float MULTI_HOLE_ORBIT_RADIANS_PER_SECOND = 1.0f;

constexpr gl2d::Color BACKGROUND_COLOR(12, 12, 18);
constexpr gl2d::Color PANEL_COLOR(30, 30, 38);
constexpr gl2d::Color OUTLINE_COLOR(14, 14, 18);

constexpr gl2d::Color STAR_COLOR(255, 196, 64);
constexpr gl2d::Color NONZERO_ADDS_COLOR(102, 170, 255);
constexpr gl2d::Color EVENODD_COLOR(255, 110, 150);
constexpr gl2d::Color NONZERO_CUTS_COLOR(120, 230, 150);
constexpr gl2d::Color MULTI_HOLE_COLOR(190, 150, 255);

constexpr gl2d::Color TITLE_COLOR(220, 220, 230);
constexpr gl2d::Color SUBTITLE_COLOR(130, 130, 145);
constexpr gl2d::Color CAPTION_COLOR(210, 210, 220);
constexpr gl2d::Color SUBCAPTION_COLOR(120, 120, 135);

constexpr float TITLE_CHARACTER_SIZE = 22.0f;
constexpr float SUBTITLE_CHARACTER_SIZE = 15.0f;
constexpr float CAPTION_CHARACTER_SIZE = 19.0f;
constexpr float SUBCAPTION_CHARACTER_SIZE = 14.0f;

/**
 * A soft background square behind one panel, the same "one cell per shape" grid marker
 * examples/canvasshapes's drawPanel uses.
 */
void drawPanelBackground(gl2d::Canvas& canvas, float centerX) {
	canvas.setFillColor(PANEL_COLOR);
	canvas.fillRect(centerX - PANEL_SIZE * 0.5f, SHAPE_CENTER_Y - PANEL_SIZE * 0.5f, PANEL_SIZE,
			PANEL_SIZE);
}

/**
 * Builds a five-point star's local path, centered on the origin: outer and inner points alternate
 * around the circle, so the result is a plain concave decagon -- no self-intersection, just the
 * kind of non-convex contour a fan triangulated from the first point gets wrong (see this file's
 * top-of-file documentation).
 */
void buildStarPath(gl2d::Canvas& canvas, int points, float outerRadius, float innerRadius) {
	canvas.beginPath();
	for (int i = 0; i < points * 2; ++i) {
		float radius = (i % 2 == 0) ? outerRadius : innerRadius;
		float angle = gl2d::toRadians(-90.0f + 180.0f * static_cast<float>(i) / static_cast<float>(points));
		float x = std::cos(angle) * radius;
		float y = std::sin(angle) * radius;
		if (i == 0) {
			canvas.moveTo(x, y);
		} else {
			canvas.lineTo(x, y);
		}
	}
	canvas.closePath();
}

/**
 * Appends a square subpath (top-left, top-right, bottom-right, bottom-left) as a new subpath in the
 * current path, without clearing what's already there -- so an outer square built with this and a
 * hole built with this or buildSquarePathReversed end up as two subpaths of the same path, exactly
 * like Canvas::fill's class documentation describes.
 */
void buildSquarePath(gl2d::Canvas& canvas, float halfSize) {
	canvas.moveTo(-halfSize, -halfSize);
	canvas.lineTo(halfSize, -halfSize);
	canvas.lineTo(halfSize, halfSize);
	canvas.lineTo(-halfSize, halfSize);
	canvas.closePath();
}

/**
 * The same square as buildSquarePath, geometrically, but listed in the opposite point order (top-
 * left, bottom-left, bottom-right, top-right) -- so a subpath built with this one winds the opposite
 * direction from one built with buildSquarePath, which is all that separates panel 4's "cuts a hole"
 * from panel 2's "adds fill" under the default NonZero rule.
 */
void buildSquarePathReversed(gl2d::Canvas& canvas, float halfSize) {
	canvas.moveTo(-halfSize, -halfSize);
	canvas.lineTo(-halfSize, halfSize);
	canvas.lineTo(halfSize, halfSize);
	canvas.lineTo(halfSize, -halfSize);
	canvas.closePath();
}

/**
 * One fillText() call centered on x via TextAlign::Center, restored to Left afterwards -- every
 * caption in this example uses this instead of measureText's manual half-width offset.
 */
void drawCenteredText(gl2d::Canvas& canvas, const std::string& text, float x, float y) {
	canvas.setTextAlign(gl2d::TextAlign::Center);
	canvas.fillText(text, x, y);
	canvas.setTextAlign(gl2d::TextAlign::Left);
}

} /* namespace */

int main() {
	gl2d::WindowProps windowProps("gl2d canvas fill rules", WINDOW_WIDTH, WINDOW_HEIGHT);
	gl2d::RenderWindow window(windowProps);
	gl2d::Canvas canvas(window);

	bool antialiasingEnabled = true;

	auto labelFont = std::make_shared<gl2d::Font>("assets/Roboto-Regular.ttf");
	canvas.setFont(labelFont);

	float col1 = COLUMN_WIDTH * 0.5f;
	float col2 = COLUMN_WIDTH * 1.5f;
	float col3 = COLUMN_WIDTH * 2.5f;
	float col4 = COLUMN_WIDTH * 3.5f;
	float col5 = COLUMN_WIDTH * 4.5f;

	gl2d::Clock frameClock;
	float time = 0.0f;

	while (!window.shouldClose()) {
		while (std::optional<gl2d::Event> event = window.pollEvent()) {
			if (event->is<gl2d::Event::Closed>()) {
				window.close();
			} else if (const auto* key = event->getIf<gl2d::Event::KeyPressed>()) {
				if (key->code == gl2d::Keyboard::Key::Escape) {
					window.close();
				} else if (key->code == gl2d::Keyboard::Key::Space) {
					antialiasingEnabled = !antialiasingEnabled;
				}
			}
		}

		canvas.setAntialiasing(antialiasingEnabled);
		time += frameClock.restart().asSeconds();

		window.clear(BACKGROUND_COLOR);

		drawPanelBackground(canvas, col1);
		drawPanelBackground(canvas, col2);
		drawPanelBackground(canvas, col3);
		drawPanelBackground(canvas, col4);
		drawPanelBackground(canvas, col5);

		/* Panel 1: concave star, spinning so every notch sweeps past over time. */
		canvas.save();
		canvas.translate(col1, SHAPE_CENTER_Y);
		canvas.rotate(time * STAR_SPIN_RADIANS_PER_SECOND);
		buildStarPath(canvas, STAR_POINTS, STAR_OUTER_RADIUS, STAR_INNER_RADIUS);
		canvas.setFillColor(STAR_COLOR);
		canvas.fill();
		canvas.setStrokeColor(OUTLINE_COLOR);
		canvas.setLineWidth(2.0f);
		canvas.stroke();
		canvas.restore();

		/* Panels 2-4: the same pulsing nested-square pair, filled three different ways -- see this
		 * file's top-of-file documentation for what each one demonstrates. */
		float holeHalf = HOLE_HALF_SIZE_MIN
				+ (std::sin(time * HOLE_PULSE_RADIANS_PER_SECOND) * 0.5f + 0.5f)
						* (HOLE_HALF_SIZE_MAX - HOLE_HALF_SIZE_MIN);
		float nestedSpin = time * NESTED_SPIN_RADIANS_PER_SECOND;

		canvas.save();
		canvas.translate(col2, SHAPE_CENTER_Y);
		canvas.rotate(nestedSpin);
		canvas.beginPath();
		buildSquarePath(canvas, SQUARE_HALF_SIZE);
		buildSquarePath(canvas, holeHalf);
		canvas.setFillColor(NONZERO_ADDS_COLOR);
		canvas.fill();
		canvas.restore();

		canvas.save();
		canvas.translate(col3, SHAPE_CENTER_Y);
		canvas.rotate(nestedSpin);
		canvas.beginPath();
		buildSquarePath(canvas, SQUARE_HALF_SIZE);
		buildSquarePath(canvas, holeHalf);
		canvas.setFillColor(EVENODD_COLOR);
		canvas.fill(gl2d::FillRule::EvenOdd);
		canvas.restore();

		canvas.save();
		canvas.translate(col4, SHAPE_CENTER_Y);
		canvas.rotate(nestedSpin);
		canvas.beginPath();
		buildSquarePath(canvas, SQUARE_HALF_SIZE);
		buildSquarePathReversed(canvas, holeHalf);
		canvas.setFillColor(NONZERO_CUTS_COLOR);
		canvas.fill();
		canvas.restore();

		/* Panel 5: two holes orbiting inside one outer circle, both wound opposite to it via arc's
		 * own counterclockwise parameter. */
		canvas.save();
		canvas.translate(col5, SHAPE_CENTER_Y);
		float orbitAngle = time * MULTI_HOLE_ORBIT_RADIANS_PER_SECOND;
		float hole1X = std::cos(orbitAngle) * MULTI_HOLE_ORBIT_RADIUS;
		float hole1Y = std::sin(orbitAngle) * MULTI_HOLE_ORBIT_RADIUS;
		float hole2X = std::cos(orbitAngle + gl2d::PI) * MULTI_HOLE_ORBIT_RADIUS;
		float hole2Y = std::sin(orbitAngle + gl2d::PI) * MULTI_HOLE_ORBIT_RADIUS;
		canvas.beginPath();
		canvas.arc(0.0f, 0.0f, MULTI_HOLE_OUTER_RADIUS, 0.0f, 2.0f * gl2d::PI);
		/* moveTo first: arc() only starts a *new* subpath when the whole path is still empty --
		 * otherwise, like the real API, it continues the current one, connected by an implicit line
		 * (see Canvas::arc's documentation). Without these, both holes would land as extra points on
		 * the outer circle's own subpath instead of as separate hole subpaths. moveTo lands exactly
		 * on each arc's own first sampled point (angle 0, i.e. (cx + r, cy)), so the implicit segment
		 * it introduces has zero length. */
		canvas.moveTo(hole1X + MULTI_HOLE_RADIUS, hole1Y);
		canvas.arc(hole1X, hole1Y, MULTI_HOLE_RADIUS, 0.0f, 2.0f * gl2d::PI, true);
		canvas.moveTo(hole2X + MULTI_HOLE_RADIUS, hole2Y);
		canvas.arc(hole2X, hole2Y, MULTI_HOLE_RADIUS, 0.0f, 2.0f * gl2d::PI, true);
		canvas.setFillColor(MULTI_HOLE_COLOR);
		canvas.fill();
		canvas.restore();

		/* Captions: what each panel is (top line) and what it demonstrates (bottom line). */
		canvas.setCharacterSize(CAPTION_CHARACTER_SIZE);
		canvas.setFillColor(CAPTION_COLOR);
		drawCenteredText(canvas, "Concave", col1, CAPTION_Y);
		drawCenteredText(canvas, "NonZero", col2, CAPTION_Y);
		drawCenteredText(canvas, "EvenOdd", col3, CAPTION_Y);
		drawCenteredText(canvas, "NonZero", col4, CAPTION_Y);
		drawCenteredText(canvas, "Multiple holes", col5, CAPTION_Y);

		canvas.setCharacterSize(SUBCAPTION_CHARACTER_SIZE);
		canvas.setFillColor(SUBCAPTION_COLOR);
		drawCenteredText(canvas, "star, ear-clipped", col1, SUBCAPTION_Y);
		drawCenteredText(canvas, "same winding: adds", col2, SUBCAPTION_Y);
		drawCenteredText(canvas, "always cuts", col3, SUBCAPTION_Y);
		drawCenteredText(canvas, "opposite winding: cuts", col4, SUBCAPTION_Y);
		drawCenteredText(canvas, "one outer, two holes", col5, SUBCAPTION_Y);

		/* Title, top-left like examples/canvasshapes's antialiasing line. */
		canvas.setCharacterSize(TITLE_CHARACTER_SIZE);
		canvas.setFillColor(TITLE_COLOR);
		canvas.fillText("Canvas::fill() -- ear clipping & FillRule", 20.0f, TITLE_Y);

		canvas.setCharacterSize(SUBTITLE_CHARACTER_SIZE);
		canvas.setFillColor(SUBTITLE_COLOR);
		canvas.fillText(antialiasingEnabled ? "Antialiasing: ON (Space to toggle)"
				: "Antialiasing: OFF (Space to toggle)", 20.0f, SUBTITLE_Y);

		window.display();
	}

	return 0;
}
