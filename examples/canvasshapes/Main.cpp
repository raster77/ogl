#include "gl2d/Gl2d.hpp"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

/*
 * A gallery of Canvas shapes -- square, circle, triangle, arc, a curve, an ellipse, a rounded
 * rectangle, a gradient-filled circle, a dashed circle, a line-capped segment, two composited
 * circles, an aligned text label, and an outlined text label -- each drawn both filled (top row)
 * and stroked only (bottom row) where that split makes sense, in the style of examples/shapes but
 * built entirely on gl2d::Canvas instead of RectangleShape/CircleShape/ConvexShape. Unlike
 * examples/canvas's paint app, nothing here needs to persist across frames, so this uses the
 * ordinary clear-draw-display loop every other example does: Canvas is happy either way, since it
 * just submits geometry to whatever render target is currently active.
 *
 * Nine columns no longer fit at the original six-column footprint, so every shape here is
 * smaller (a 45px radius/half-size instead of 65px, PANEL_MARGIN shrunk to match) -- the gallery
 * trades individual shape size for column count rather than growing the window. Three more
 * columns (line cap, composite operation, text alignment) pushed past what that same trade could
 * do without cramping the smallest existing shapes further, so those three widened the window
 * instead (WINDOW_WIDTH scaled with the column count, to keep every column's share of it
 * unchanged). A thirteenth column (pattern) widened it the same way -- but a fourteenth (stroke
 * text) would have pushed a single-row window past what fits on a typical screen at all, so the
 * gallery wraps into a two-row grid instead (GRID_COLUMNS shapes per row, stacked GRID_ROWS deep)
 * rather than widening further. WINDOW_WIDTH now scales with GRID_COLUMNS, not SHAPE_COUNT.
 *
 * Six things worth noticing in the code:
 * - The square, triangle, curve and rounded rectangle wrap their drawing in
 *   save()/translate()/rotate()/restore() so the rotation only affects that one shape's local
 *   coordinates rather than accumulating onto whatever is drawn after it -- the same reason
 *   examples/canvas's spinner does the same.
 * - The circle's path (beginPath/arc/closePath) is built once per frame and then both fill()ed
 *   and stroke()d under two different transforms: fill()/stroke() read the path but never clear
 *   it, so one path definition can back as many draws as needed, each under its own CTM at the
 *   time it's called. The triangle and ellipse columns do the same with their own paths.
 * - The arc and curve columns each use two distinct paths rather than sharing one: for the arc, a
 *   moveTo(center) + arc(...) + closePath() pie slice for the filled row (the real Canvas API's own
 *   idiom for one) against a plain, unclosed arc for the stroked row; for the curve, a closed leaf
 *   built from two quadraticCurveTo calls (convex, so it fills correctly -- see Canvas.hpp) against
 *   a single open bezierCurveTo wave. Both pairs read as "the same primitive, filled vs. not" even
 *   though the filled and stroked versions aren't literally the same path.
 * - The ellipse column spins by passing `spin` straight into ellipse()'s own `rotation` parameter
 *   rather than through canvas.rotate(), to exercise that parameter specifically -- an asymmetric
 *   radiusX/radiusY is what makes the rotation visible at all, unlike the circle column.
 * - The gradient column reuses the circle column's one-path-drawn-twice idea, but swaps
 *   setFillColor/setStrokeColor for setFillGradient/setStrokeGradient: a radial gradient (bright
 *   center fading to a warm edge) for the filled row, a linear one (a cool-to-warm sweep) for the
 *   stroked row. Both gradients are built once, outside the loop, since their local-space
 *   coordinates never change frame to frame -- and neither draw call resets the gradient
 *   afterwards, since it's scoped by the same save()/restore() pair as the translate() that
 *   positions it, the same way every other column leaves its flat color set rather than resetting
 *   it.
 * - The pattern column sits right after the gradient one for the same reason they're both
 *   fillStyle/strokeStyle sources: setFillPattern/setStrokePattern instead of setFillGradient/
 *   setStrokeGradient, both rows sharing one CanvasPattern built (like the gradients) once outside
 *   the loop from a small procedural checkerboard Texture2D -- there's no createConicGradient-style
 *   variety to split across the two rows, so both just fill()/stroke() the same circle path with
 *   it. Unlike a gradient, which this engine can only approximate by subdividing the fill into a
 *   mesh and sampling once per vertex (see CanvasGradient's own class documentation), a pattern is
 *   sampled by the GPU once per pixel -- the checkerboard's hard square edges stay crisp at any
 *   size here, where a gradient mesh would facet under the same close-up scrutiny.
 * - The dash column is the one place this gallery breaks its own fill-top/stroke-bottom rule: a
 *   dash pattern is a stroke()-only concept (there's no dashed-fill equivalent), so both rows
 *   stroke() the same circle path, one with a static setLineDash() pattern, the other with the
 *   same pattern plus an animated setLineDashOffset() -- the classic "marching ants" look, and the
 *   most recognizable way to show a dash offset is actually doing something.
 * - The caption under each column is one fillText() call, centered with measureText() rather than a
 *   hardcoded offset. This is the one thing in the file that touches assets/: unlike the rest of
 *   this gallery, fillText needs a loaded Font, so this example (unlike examples/shapes/particles/
 *   primitives/rendertexture, which stay asset-free on purpose) loads assets/Roboto-Regular.ttf. If
 *   that load ever failed, the captions would simply not draw -- fillText degrades the same way
 *   every other asset-backed draw call in this engine does, rather than crashing.
 * - The stroke text column is the one place this gallery breaks its own "fill vs. stroke of the
 *   same shape" rule on purpose, to show off strokeText()'s own two-sided nature instead: the top
 *   row calls strokeText() alone, which -- since Font has no vector contour to trace a hollow ring
 *   along, see Canvas.hpp's class documentation -- comes out as a solid, rounded-edge blob in the
 *   stroke color rather than a thin outline around empty space; the bottom row calls strokeText()
 *   immediately before fillText() at the same anchor, the idiom that approximation is built for,
 *   and reads as properly outlined text because the dilated stroke silhouette is a strict superset
 *   of the fill glyph and peeks out from behind it on every side. Both rows pulse setLineWidth()
 *   through the same strokePulse the circle column's stroke already uses, so the outline visibly
 *   breathes rather than sitting at one fixed thickness.
 */

namespace {

constexpr std::size_t SHAPE_COUNT = 14;

/* Fourteen columns no longer fit on one row within a typical screen's width once WINDOW_WIDTH keeps
 * scaling with SHAPE_COUNT the way every earlier column addition grew it (see the file's top-of-file
 * documentation) -- past roughly 1920px wide, the rightmost column or two land off-screen. So the
 * gallery wraps into a two-row grid instead: GRID_COLUMNS shapes per row, GRID_ROWS rows of them
 * stacked vertically, each row still carrying its own filled/stroked pair the same way the old single
 * row did -- a column in row 1 sits directly below the same-indexed column in row 0. SHAPE_COUNT must
 * stay an exact multiple of GRID_COLUMNS; nothing here reflows a partial last row. */
constexpr std::size_t GRID_COLUMNS = 7;
constexpr std::size_t GRID_ROWS = SHAPE_COUNT / GRID_COLUMNS;
static_assert(GRID_ROWS * GRID_COLUMNS == SHAPE_COUNT,
		"SHAPE_COUNT must be an exact multiple of GRID_COLUMNS");

/* The original nine-column layout's per-column share of the window, preserved as columns are
 * added rather than left to shrink -- see the file's top-of-file documentation. The window is now
 * sized to one grid row (GRID_COLUMNS shapes) rather than the full SHAPE_COUNT. */
constexpr float COLUMN_WIDTH = 1280.0f / 9.0f;
constexpr int WINDOW_WIDTH = static_cast<int>(COLUMN_WIDTH * static_cast<float>(GRID_COLUMNS)) + 100;

/* Vertical layout of one grid row ("band"): FILLED/STROKED_Y_IN_BAND are the filled/stroked
 * sub-row's Y offset from that band's own top, spaced to clear the tallest panel in the gallery (the
 * composite column's, 142px) on both sides with room to spare; BAND_HEIGHT is the offset from one
 * band's top to the next, leaving margin past the stroked row before the following band begins. */
constexpr float FILLED_Y_IN_BAND = 150.0f;
constexpr float STROKED_Y_IN_BAND = 340.0f;
constexpr float BAND_HEIGHT = 460.0f;
constexpr int WINDOW_HEIGHT = static_cast<int>(BAND_HEIGHT * static_cast<float>(GRID_ROWS)) + 40;

/* Every shape spans the same 90x90 footprint (a radius of 45 -- half of SQUARE_SIZE -- for
 * everything measured by radius) so their panels come out a uniform size across the gallery;
 * kept as separate constants, one per column, rather than a single shared one, since each still
 * means something different (a circumradius, an arc radius, a leaf's half-width). The ellipse
 * column is the one deliberate exception -- it needs unequal X/Y radii for its rotation to read
 * as anything at all -- and the rounded rectangle reuses SQUARE_SIZE for its own footprint. */
constexpr float SQUARE_SIZE = 90.0f;
constexpr float CIRCLE_RADIUS = 45.0f;
constexpr float TRIANGLE_RADIUS = 45.0f;
constexpr float ARC_RADIUS = 45.0f;
constexpr float CURVE_RADIUS = 45.0f;
constexpr float ELLIPSE_RADIUS_X = 50.0f;
constexpr float ELLIPSE_RADIUS_Y = 32.0f;
constexpr float ROUND_RECT_SIZE = 90.0f;
constexpr float ROUND_RECT_RADIUS = 22.0f;
constexpr float GRADIENT_RADIUS = 45.0f;
constexpr float PATTERN_RADIUS = 45.0f;
constexpr float DASH_RADIUS = 45.0f;

constexpr float SPIN_RADIANS_PER_SECOND = 0.6f;
constexpr float STROKE_WIDTH = 4.0f;
constexpr float STROKE_WIDTH_MIN = 1.5f;
constexpr float STROKE_WIDTH_MAX = 8.0f;
constexpr float STROKE_PULSE_SPEED = 1.5f;
constexpr float PANEL_MARGIN = 30.0f;

/* The dash column's pattern (14px on, 8px off) and the speed its bottom row's offset animates at,
 * in units per second -- negative in the draw call so the ants march clockwise, the same direction
 * the arc/gradient columns already sweep. */
constexpr float DASH_ON_LENGTH = 14.0f;
constexpr float DASH_OFF_LENGTH = 8.0f;
constexpr float DASH_OFFSET_SPEED = 40.0f;

/* Pattern column: a procedural checkerboard Texture2D, PATTERN_CELLS_PER_AXIS alternating-color
 * cells per side, each PATTERN_CELL_TEXELS texels wide -- so the pattern tiles
 * PATTERN_RADIUS * 2 / (PATTERN_CELLS_PER_AXIS * PATTERN_CELL_TEXELS) times across the column's
 * circle, a few squares' worth. setSmooth(false) on the texture keeps the squares' edges crisp
 * (GL_NEAREST) rather than blurring them into a soft gradient. */
constexpr int PATTERN_CELLS_PER_AXIS = 4;
constexpr int PATTERN_CELL_TEXELS = 4;
constexpr int PATTERN_TEXTURE_SIZE = PATTERN_CELLS_PER_AXIS * PATTERN_CELL_TEXELS;

constexpr float ARC_START_ANGLE = -gl2d::PI * 0.5f;
constexpr float ARC_SWEEP_MIN = gl2d::PI * 0.6f;
constexpr float ARC_SWEEP_MAX = gl2d::PI * 1.7f;
constexpr float ARC_SWEEP_SPEED = 0.8f;

/* Line cap column: a short, thick open segment, cycling through the three LineCap styles every
 * LINE_CAP_CYCLE_SECONDS -- the bottom row is offset by one step in the cycle (see main()) so the
 * two rows rarely show the same style at once and all three become visible within a few seconds. */
constexpr float LINE_CAP_SEGMENT_LENGTH = 70.0f;
constexpr float LINE_CAP_LINE_WIDTH = 22.0f;
constexpr float LINE_CAP_CYCLE_SECONDS = 1.5f;

/* Composite operation column: two overlapping circles per row, the second drawn under a
 * different CompositeOperation than the default SourceOver -- the overlap itself is the
 * demonstration, brightened by Lighter (additive) in the top row and darkened by Multiply in the
 * bottom one, both readable at a glance against the plain SourceOver overlap either row would
 * show without setGlobalCompositeOperation. */
constexpr float COMPOSITE_SHAPE_RADIUS = 34.0f;
constexpr float COMPOSITE_SHAPE_OFFSET = 22.0f;

/* Text alignment column: a small anchor dot marks the same fixed local-space point in both rows,
 * with fillText positioned relative to it under a different textAlign/textBaseline pair -- the
 * strings double as their own captions, naming the alignment they demonstrate. */
constexpr float TEXT_ALIGN_ANCHOR_RADIUS = 4.0f;
constexpr float TEXT_ALIGN_CHARACTER_SIZE = 26.0f;

/* Stroke text column: a bigger character size than the text alignment column's, so the outline the
 * bottom row's pulsing setLineWidth() traces stays legible against the letterforms rather than
 * swallowing their counters at a small size. */
constexpr float STROKE_TEXT_CHARACTER_SIZE = 34.0f;

constexpr gl2d::Color PANEL_COLOR(32, 32, 40);
constexpr gl2d::Color STROKE_COLOR(230, 230, 230);
constexpr gl2d::Color SQUARE_COLOR(51, 153, 230);
constexpr gl2d::Color CIRCLE_COLOR(76, 230, 102);
constexpr gl2d::Color TRIANGLE_COLOR(235, 200, 60);
constexpr gl2d::Color ARC_COLOR(230, 90, 230);
constexpr gl2d::Color CURVE_COLOR(90, 200, 230);
constexpr gl2d::Color ELLIPSE_COLOR(255, 140, 80);
constexpr gl2d::Color ROUND_RECT_COLOR(140, 120, 230);
constexpr gl2d::Color DASH_COLOR(245, 200, 90);

constexpr gl2d::Color GLOW_CENTER_COLOR(255, 245, 200);
constexpr gl2d::Color GLOW_EDGE_COLOR(255, 90, 40);
constexpr gl2d::Color SWEEP_START_COLOR(90, 200, 255);
constexpr gl2d::Color SWEEP_END_COLOR(230, 90, 230);

constexpr gl2d::Color PATTERN_COLOR_A(250, 210, 60);
constexpr gl2d::Color PATTERN_COLOR_B(60, 70, 90);

constexpr gl2d::Color LINE_CAP_COLOR(120, 200, 255);

constexpr gl2d::Color COMPOSITE_BASE_COLOR(210, 60, 40);
constexpr gl2d::Color COMPOSITE_LIGHTER_COLOR(40, 200, 120);
constexpr gl2d::Color COMPOSITE_MULTIPLY_COLOR(120, 130, 255);

constexpr gl2d::Color TEXT_ALIGN_ANCHOR_COLOR(255, 210, 90);

constexpr gl2d::Color STROKE_TEXT_FILL_COLOR(255, 225, 130);
constexpr gl2d::Color STROKE_TEXT_OUTLINE_COLOR(140, 40, 170);

constexpr float LABEL_CHARACTER_SIZE = 18.0f;
constexpr gl2d::Color LABEL_COLOR(150, 150, 165);

/**
 * A soft background square behind one shape, marking out the grid's cells (one column per shape,
 * "filled" on top / "stroked" on the bottom) the same way examples/shapes's panels do -- drawn with
 * Canvas itself rather than a RectangleShape, since this example stays on one drawing API throughout.
 */
void drawPanel(gl2d::Canvas& canvas, const gl2d::Vec2& center, float contentSize) {
	float size = contentSize + PANEL_MARGIN;
	canvas.setFillColor(PANEL_COLOR);
	canvas.fillRect(center.x - size * 0.5f, center.y - size * 0.5f, size, size);
}

/**
 * Builds a regular polygon's local path, centered on the origin and starting from the top vertex --
 * the same construction examples/shapes's regularPolygonPoints uses for ConvexShape, here fed into
 * Canvas's path instead. Left for the caller to fill()/stroke() under whatever transform it wants;
 * building it doesn't draw anything by itself.
 */
void buildRegularPolygonPath(gl2d::Canvas& canvas, int sides, float radius) {
	canvas.beginPath();
	for (int i = 0; i < sides; ++i) {
		float angle = gl2d::toRadians(360.0f * static_cast<float>(i) / static_cast<float>(sides) - 90.0f);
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
 * Builds a leaf/lens shape's local path, pointed at both ends and centered on the origin, out of
 * two quadraticCurveTo calls -- one edge bulging up, the other down, back to the start point. Their
 * control points sit close enough to the tips that the boundary never dips inward, so the shape
 * stays convex and fills correctly (see Canvas.hpp's note on fill()). Left for the caller to
 * fill()/stroke() under whatever transform it wants, the same as buildRegularPolygonPath.
 */
void buildLeafPath(gl2d::Canvas& canvas, float radius) {
	canvas.beginPath();
	canvas.moveTo(-radius, 0.0f);
	canvas.quadraticCurveTo(0.0f, -radius * 0.8f, radius, 0.0f);
	canvas.quadraticCurveTo(0.0f, radius * 0.8f, -radius, 0.0f);
	canvas.closePath();
}

/**
 * Builds the pattern column's checkerboard texture: PATTERN_CELLS_PER_AXIS x PATTERN_CELLS_PER_AXIS
 * cells, each PATTERN_CELL_TEXELS texels square, alternating PATTERN_COLOR_A/PATTERN_COLOR_B in the
 * usual checkerboard parity ((cellX + cellY) % 2). Built once, like the gradient column's two
 * gradients, since nothing about it changes frame to frame.
 */
std::shared_ptr<gl2d::Texture2D> buildCheckerboardTexture() {
	auto texture = std::make_shared<gl2d::Texture2D>(PATTERN_TEXTURE_SIZE, PATTERN_TEXTURE_SIZE);
	texture->setSmooth(false);

	std::vector<uint8_t> texels(static_cast<std::size_t>(PATTERN_TEXTURE_SIZE) * PATTERN_TEXTURE_SIZE
			* 4);
	for (int y = 0; y < PATTERN_TEXTURE_SIZE; ++y) {
		for (int x = 0; x < PATTERN_TEXTURE_SIZE; ++x) {
			int cellX = x / PATTERN_CELL_TEXELS;
			int cellY = y / PATTERN_CELL_TEXELS;
			const gl2d::Color& color = (cellX + cellY) % 2 == 0 ? PATTERN_COLOR_A : PATTERN_COLOR_B;

			std::size_t offset = (static_cast<std::size_t>(y) * PATTERN_TEXTURE_SIZE
					+ static_cast<std::size_t>(x)) * 4;
			texels[offset + 0] = color.r;
			texels[offset + 1] = color.g;
			texels[offset + 2] = color.b;
			texels[offset + 3] = color.a;
		}
	}
	texture->setData(texels.data(), static_cast<uint32_t>(texels.size()));

	return texture;
}

} /* namespace */

int main() {
	gl2d::WindowProps windowProps("gl2d canvas shapes", WINDOW_WIDTH, WINDOW_HEIGHT);
	gl2d::RenderWindow window(windowProps);
	gl2d::Canvas canvas(window);

	bool antialiasingEnabled = true;

	/* GRID_COLUMNS evenly spaced X slots, each centered at (2c+1)/(2*GRID_COLUMNS) -- the same "one
	 * slot per shape" spacing the layout has used since the original six-column version -- shared by
	 * both grid rows, so a column in row 1 sits directly below the same-indexed column in row 0. */
	float columnXs[GRID_COLUMNS];
	for (std::size_t c = 0; c < GRID_COLUMNS; ++c) {
		columnXs[c] = static_cast<float>(WINDOW_WIDTH)
				* (2.0f * static_cast<float>(c) + 1.0f) / (2.0f * static_cast<float>(GRID_COLUMNS));
	}

	/* Row 0's filled/stroked/caption Y, then row 1's, each offset by BAND_HEIGHT from the last --
	 * see BAND_HEIGHT/FILLED_Y_IN_BAND/STROKED_Y_IN_BAND's doc comment above for the spacing. */
	float bandFilledY[GRID_ROWS];
	float bandStrokedY[GRID_ROWS];
	float bandLabelY[GRID_ROWS];
	for (std::size_t r = 0; r < GRID_ROWS; ++r) {
		float bandTop = BAND_HEIGHT * static_cast<float>(r);
		bandFilledY[r] = bandTop + FILLED_Y_IN_BAND;
		bandStrokedY[r] = bandTop + STROKED_Y_IN_BAND;
		bandLabelY[r] = bandTop + (FILLED_Y_IN_BAND + STROKED_Y_IN_BAND) * 0.5f;
	}

	float squareX = columnXs[0];
	float circleX = columnXs[1];
	float triangleX = columnXs[2];
	float arcX = columnXs[3];
	float curveX = columnXs[4];
	float ellipseX = columnXs[5];
	float roundRectX = columnXs[6];
	/* Row 1 reuses the same seven X slots as row 0 -- see the comment on columnXs above. */
	float gradientX = columnXs[0];
	float patternX = columnXs[1];
	float dashX = columnXs[2];
	float lineCapX = columnXs[3];
	float compositeX = columnXs[4];
	float textAlignX = columnXs[5];
	float strokeTextX = columnXs[6];

	float filledY0 = bandFilledY[0];
	float strokedY0 = bandStrokedY[0];
	float filledY1 = bandFilledY[1];
	float strokedY1 = bandStrokedY[1];

	const char* labels[SHAPE_COUNT] = { "Square", "Circle", "Triangle", "Arc", "Curve", "Ellipse",
			"Round Rect", "Gradient", "Pattern", "Dash", "Line Cap", "Composite", "Text Align",
			"Stroke Text" };
	float labelXs[SHAPE_COUNT] = { squareX, circleX, triangleX, arcX, curveX, ellipseX, roundRectX,
			gradientX, patternX, dashX, lineCapX, compositeX, textAlignX, strokeTextX };
	/* First GRID_COLUMNS captions sit under row 0, the rest under row 1 -- matching each shape's own
	 * band above. */
	float labelYs[SHAPE_COUNT] = { bandLabelY[0], bandLabelY[0], bandLabelY[0], bandLabelY[0],
			bandLabelY[0], bandLabelY[0], bandLabelY[0], bandLabelY[1], bandLabelY[1], bandLabelY[1],
			bandLabelY[1], bandLabelY[1], bandLabelY[1], bandLabelY[1] };

	constexpr gl2d::LineCap LINE_CAP_STYLES[3] = { gl2d::LineCap::Butt, gl2d::LineCap::Round,
			gl2d::LineCap::Square };

	auto labelFont = std::make_shared<gl2d::Font>("assets/Roboto-Regular.ttf");
	canvas.setFont(labelFont);
	canvas.setCharacterSize(LABEL_CHARACTER_SIZE);

	/* Built once, not per frame: a CanvasGradient's coordinates are local-space, and both of these
	 * stay centered on the gradient column's shape regardless of when they're drawn with. */
	auto glowGradient = canvas.createRadialGradient(0.0f, 0.0f, 0.0f, 0.0f, 0.0f, GRADIENT_RADIUS);
	glowGradient->addColorStop(0.0f, GLOW_CENTER_COLOR);
	glowGradient->addColorStop(1.0f, GLOW_EDGE_COLOR);

	auto sweepGradient = canvas.createLinearGradient(-GRADIENT_RADIUS, 0.0f, GRADIENT_RADIUS, 0.0f);
	sweepGradient->addColorStop(0.0f, SWEEP_START_COLOR);
	sweepGradient->addColorStop(1.0f, SWEEP_END_COLOR);

	/* Built once too, for the same reason: a CanvasPattern's texture coordinates are derived from
	 * local-space position at draw time (see CanvasPattern.hpp), so there's nothing frame-dependent
	 * to rebuild. */
	auto checkerboardTexture = buildCheckerboardTexture();
	auto checkerboardPattern = canvas.createPattern(checkerboardTexture, gl2d::PatternRepetition::Repeat);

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

		/* A style property like globalAlpha, not a one-shot flag: set once here on the base state
		 * so every save()/restore() pair below (each starting from a copy of it) inherits it,
		 * rather than needing to be threaded into each shape's own block. */
		canvas.setAntialiasing(antialiasingEnabled);

		time += frameClock.restart().asSeconds();
		float spin = time * SPIN_RADIANS_PER_SECOND;
		float strokePulse = std::sin(time * STROKE_PULSE_SPEED) * 0.5f + 0.5f;
		float pulsingStrokeWidth = STROKE_WIDTH_MIN + strokePulse * (STROKE_WIDTH_MAX - STROKE_WIDTH_MIN);
		float arcSweep = ARC_SWEEP_MIN
				+ (std::sin(time * ARC_SWEEP_SPEED) * 0.5f + 0.5f) * (ARC_SWEEP_MAX - ARC_SWEEP_MIN);
		float arcEndAngle = ARC_START_ANGLE + arcSweep;
		int lineCapTopIndex = static_cast<int>(time / LINE_CAP_CYCLE_SECONDS) % 3;
		int lineCapBottomIndex = (lineCapTopIndex + 1) % 3;

		window.clear(gl2d::Color(12, 12, 18));

		drawPanel(canvas, gl2d::Vec2(squareX, filledY0), SQUARE_SIZE);
		drawPanel(canvas, gl2d::Vec2(squareX, strokedY0), SQUARE_SIZE);
		drawPanel(canvas, gl2d::Vec2(circleX, filledY0), CIRCLE_RADIUS * 2.0f);
		drawPanel(canvas, gl2d::Vec2(circleX, strokedY0), CIRCLE_RADIUS * 2.0f);
		drawPanel(canvas, gl2d::Vec2(triangleX, filledY0), TRIANGLE_RADIUS * 2.0f);
		drawPanel(canvas, gl2d::Vec2(triangleX, strokedY0), TRIANGLE_RADIUS * 2.0f);
		drawPanel(canvas, gl2d::Vec2(arcX, filledY0), ARC_RADIUS * 2.0f);
		drawPanel(canvas, gl2d::Vec2(arcX, strokedY0), ARC_RADIUS * 2.0f);
		drawPanel(canvas, gl2d::Vec2(curveX, filledY0), CURVE_RADIUS * 2.0f);
		drawPanel(canvas, gl2d::Vec2(curveX, strokedY0), CURVE_RADIUS * 2.0f);
		drawPanel(canvas, gl2d::Vec2(ellipseX, filledY0), ELLIPSE_RADIUS_X * 2.0f);
		drawPanel(canvas, gl2d::Vec2(ellipseX, strokedY0), ELLIPSE_RADIUS_X * 2.0f);
		drawPanel(canvas, gl2d::Vec2(roundRectX, filledY0), ROUND_RECT_SIZE);
		drawPanel(canvas, gl2d::Vec2(roundRectX, strokedY0), ROUND_RECT_SIZE);
		drawPanel(canvas, gl2d::Vec2(gradientX, filledY1), GRADIENT_RADIUS * 2.0f);
		drawPanel(canvas, gl2d::Vec2(gradientX, strokedY1), GRADIENT_RADIUS * 2.0f);
		drawPanel(canvas, gl2d::Vec2(patternX, filledY1), PATTERN_RADIUS * 2.0f);
		drawPanel(canvas, gl2d::Vec2(patternX, strokedY1), PATTERN_RADIUS * 2.0f);
		drawPanel(canvas, gl2d::Vec2(dashX, filledY1), DASH_RADIUS * 2.0f);
		drawPanel(canvas, gl2d::Vec2(dashX, strokedY1), DASH_RADIUS * 2.0f);
		drawPanel(canvas, gl2d::Vec2(lineCapX, filledY1), LINE_CAP_SEGMENT_LENGTH + LINE_CAP_LINE_WIDTH);
		drawPanel(canvas, gl2d::Vec2(lineCapX, strokedY1), LINE_CAP_SEGMENT_LENGTH + LINE_CAP_LINE_WIDTH);
		drawPanel(canvas, gl2d::Vec2(compositeX, filledY1),
				(COMPOSITE_SHAPE_RADIUS + COMPOSITE_SHAPE_OFFSET) * 2.0f);
		drawPanel(canvas, gl2d::Vec2(compositeX, strokedY1),
				(COMPOSITE_SHAPE_RADIUS + COMPOSITE_SHAPE_OFFSET) * 2.0f);
		drawPanel(canvas, gl2d::Vec2(textAlignX, filledY1), SQUARE_SIZE + 20.0f);
		drawPanel(canvas, gl2d::Vec2(textAlignX, strokedY1), SQUARE_SIZE + 20.0f);
		drawPanel(canvas, gl2d::Vec2(strokeTextX, filledY1), SQUARE_SIZE + 20.0f);
		drawPanel(canvas, gl2d::Vec2(strokeTextX, strokedY1), SQUARE_SIZE + 20.0f);

		/* Square: fillRect/strokeRect need no path, so each instance is just its own save/translate/
		 * rotate/restore block. */
		canvas.save();
		canvas.translate(squareX, filledY0);
		canvas.rotate(spin);
		canvas.setFillColor(SQUARE_COLOR);
		canvas.fillRect(-SQUARE_SIZE * 0.5f, -SQUARE_SIZE * 0.5f, SQUARE_SIZE, SQUARE_SIZE);
		canvas.restore();

		canvas.save();
		canvas.translate(squareX, strokedY0);
		canvas.rotate(spin);
		canvas.setStrokeColor(STROKE_COLOR);
		canvas.setLineWidth(STROKE_WIDTH);
		canvas.strokeRect(-SQUARE_SIZE * 0.5f, -SQUARE_SIZE * 0.5f, SQUARE_SIZE, SQUARE_SIZE);
		canvas.restore();

		/* Circle: one local-space path (arc around the origin), fill()ed and stroke()d under two
		 * different transforms -- fill()/stroke() read the current path without clearing it. */
		canvas.beginPath();
		canvas.arc(0.0f, 0.0f, CIRCLE_RADIUS, 0.0f, 2.0f * gl2d::PI);
		canvas.closePath();

		canvas.save();
		canvas.translate(circleX, filledY0);
		canvas.setFillColor(CIRCLE_COLOR);
		canvas.fill();
		canvas.restore();

		canvas.save();
		canvas.translate(circleX, strokedY0);
		canvas.setStrokeColor(STROKE_COLOR);
		canvas.setLineWidth(pulsingStrokeWidth);
		canvas.stroke();
		canvas.restore();

		/* Triangle: same one-path-drawn-twice idea as the circle, this time under a spinning
		 * transform too. */
		buildRegularPolygonPath(canvas, 3, TRIANGLE_RADIUS);

		canvas.save();
		canvas.translate(triangleX, filledY0);
		canvas.rotate(spin);
		canvas.setFillColor(TRIANGLE_COLOR);
		canvas.fill();
		canvas.restore();

		canvas.save();
		canvas.translate(triangleX, strokedY0);
		canvas.rotate(spin);
		canvas.setStrokeColor(STROKE_COLOR);
		canvas.setLineWidth(STROKE_WIDTH);
		canvas.stroke();
		canvas.restore();

		/* Arc: two distinct paths on purpose -- a moveTo(center) + arc + closePath pie slice for the
		 * filled row (the real Canvas API's own idiom for one), and a plain, unclosed arc for the
		 * stroked row, so what's on screen is a curved line rather than a wedge outline. */
		canvas.save();
		canvas.translate(arcX, filledY0);
		canvas.beginPath();
		canvas.moveTo(0.0f, 0.0f);
		canvas.arc(0.0f, 0.0f, ARC_RADIUS, ARC_START_ANGLE, arcEndAngle);
		canvas.closePath();
		canvas.setFillColor(ARC_COLOR);
		canvas.fill();
		canvas.restore();

		canvas.save();
		canvas.translate(arcX, strokedY0);
		canvas.beginPath();
		canvas.arc(0.0f, 0.0f, ARC_RADIUS, ARC_START_ANGLE, arcEndAngle);
		canvas.setStrokeColor(STROKE_COLOR);
		canvas.setLineWidth(STROKE_WIDTH);
		canvas.stroke();
		canvas.restore();

		/* Curve: a closed leaf built from two quadraticCurveTo calls for the filled row, against a
		 * single open bezierCurveTo wave -- from the left tip to the right one, its two control
		 * points pulling in opposite directions -- for the stroked row. Different paths, like the
		 * arc column, but both are curve-only (no lineTo/arc involved) to keep this column about
		 * Bezier curves specifically. */
		canvas.save();
		canvas.translate(curveX, filledY0);
		canvas.rotate(spin);
		buildLeafPath(canvas, CURVE_RADIUS);
		canvas.setFillColor(CURVE_COLOR);
		canvas.fill();
		canvas.restore();

		canvas.save();
		canvas.translate(curveX, strokedY0);
		canvas.rotate(spin);
		canvas.beginPath();
		canvas.moveTo(-CURVE_RADIUS, 0.0f);
		canvas.bezierCurveTo(-CURVE_RADIUS * 0.3f, -CURVE_RADIUS * 1.2f, CURVE_RADIUS * 0.3f,
				CURVE_RADIUS * 1.2f, CURVE_RADIUS, 0.0f);
		canvas.setStrokeColor(STROKE_COLOR);
		canvas.setLineWidth(STROKE_WIDTH);
		canvas.stroke();
		canvas.restore();

		/* Ellipse: one local-space path (ellipse around the origin), fill()ed and stroke()d under
		 * two different transforms, same as the circle column -- except the spin drives ellipse()'s
		 * own `rotation` parameter instead of canvas.rotate(), to exercise that parameter
		 * specifically. Only visible because radiusX != radiusY; a circular ellipse would look
		 * identical at every rotation. */
		canvas.beginPath();
		canvas.ellipse(0.0f, 0.0f, ELLIPSE_RADIUS_X, ELLIPSE_RADIUS_Y, spin, 0.0f, 2.0f * gl2d::PI);
		canvas.closePath();

		canvas.save();
		canvas.translate(ellipseX, filledY0);
		canvas.setFillColor(ELLIPSE_COLOR);
		canvas.fill();
		canvas.restore();

		canvas.save();
		canvas.translate(ellipseX, strokedY0);
		canvas.setStrokeColor(STROKE_COLOR);
		canvas.setLineWidth(STROKE_WIDTH);
		canvas.stroke();
		canvas.restore();

		/* Rounded rectangle: same spin-and-restore shape as the square column, but roundRect() only
		 * defines a path -- like rect(), it needs its own beginPath() and an explicit fill()/
		 * stroke() rather than a one-call fillRect()/strokeRect() equivalent. */
		canvas.save();
		canvas.translate(roundRectX, filledY0);
		canvas.rotate(spin);
		canvas.beginPath();
		canvas.roundRect(-ROUND_RECT_SIZE * 0.5f, -ROUND_RECT_SIZE * 0.5f, ROUND_RECT_SIZE,
				ROUND_RECT_SIZE, ROUND_RECT_RADIUS);
		canvas.setFillColor(ROUND_RECT_COLOR);
		canvas.fill();
		canvas.restore();

		canvas.save();
		canvas.translate(roundRectX, strokedY0);
		canvas.rotate(spin);
		canvas.beginPath();
		canvas.roundRect(-ROUND_RECT_SIZE * 0.5f, -ROUND_RECT_SIZE * 0.5f, ROUND_RECT_SIZE,
				ROUND_RECT_SIZE, ROUND_RECT_RADIUS);
		canvas.setStrokeColor(STROKE_COLOR);
		canvas.setLineWidth(STROKE_WIDTH);
		canvas.stroke();
		canvas.restore();

		/* Gradient: the circle column's own path (same radius), filled with a radial gradient and
		 * stroked with a linear one instead of a flat color -- see the note on setFillGradient/
		 * setStrokeGradient at the top of this file. */
		canvas.beginPath();
		canvas.arc(0.0f, 0.0f, GRADIENT_RADIUS, 0.0f, 2.0f * gl2d::PI);
		canvas.closePath();

		canvas.save();
		canvas.translate(gradientX, filledY1);
		canvas.setFillGradient(glowGradient);
		canvas.fill();
		canvas.restore();

		canvas.save();
		canvas.translate(gradientX, strokedY1);
		canvas.setStrokeGradient(sweepGradient);
		canvas.setLineWidth(STROKE_WIDTH);
		canvas.stroke();
		canvas.restore();

		/* Pattern: the same circle path shape again, this time filled and stroked with the
		 * checkerboard CanvasPattern built once above -- see the note on the pattern column at the
		 * top of this file for how it differs from the gradient column right next to it. */
		canvas.beginPath();
		canvas.arc(0.0f, 0.0f, PATTERN_RADIUS, 0.0f, 2.0f * gl2d::PI);
		canvas.closePath();

		canvas.save();
		canvas.translate(patternX, filledY1);
		canvas.setFillPattern(checkerboardPattern);
		canvas.fill();
		canvas.restore();

		canvas.save();
		canvas.translate(patternX, strokedY1);
		canvas.setStrokePattern(checkerboardPattern);
		canvas.setLineWidth(STROKE_WIDTH * 2.0f);
		canvas.stroke();
		canvas.restore();

		/* Dash: the circle column's own path shape (built fresh here since the earlier one was
		 * already consumed and could differ in radius), stroked twice with setLineDash() instead of
		 * a flat line -- a static pattern for the top row, the same pattern plus an animated
		 * setLineDashOffset() for the bottom row's "marching ants". Both are stroke()-only, so this
		 * column has no fillRect()/fill() counterpart, unlike every other column in the gallery. */
		canvas.beginPath();
		canvas.arc(0.0f, 0.0f, DASH_RADIUS, 0.0f, 2.0f * gl2d::PI);
		canvas.closePath();

		canvas.save();
		canvas.translate(dashX, filledY1);
		canvas.setStrokeColor(STROKE_COLOR);
		canvas.setLineWidth(STROKE_WIDTH);
		canvas.setLineDash({ DASH_ON_LENGTH, DASH_OFF_LENGTH });
		canvas.stroke();
		canvas.restore();

		canvas.save();
		canvas.translate(dashX, strokedY1);
		canvas.setStrokeColor(DASH_COLOR);
		canvas.setLineWidth(STROKE_WIDTH);
		canvas.setLineDash({ DASH_ON_LENGTH, DASH_OFF_LENGTH });
		canvas.setLineDashOffset(-time * DASH_OFFSET_SPEED);
		canvas.stroke();
		canvas.restore();

		/* Line cap: caps only apply to an open stroke's loose ends, so -- like the dash column --
		 * this breaks the fill-top/stroke-bottom rule and gives both rows to the same short,
		 * thick, open segment instead, cycling setLineCap() between the two rows. */
		canvas.beginPath();
		canvas.moveTo(-LINE_CAP_SEGMENT_LENGTH * 0.5f, 0.0f);
		canvas.lineTo(LINE_CAP_SEGMENT_LENGTH * 0.5f, 0.0f);

		canvas.save();
		canvas.translate(lineCapX, filledY1);
		canvas.setStrokeColor(LINE_CAP_COLOR);
		canvas.setLineWidth(LINE_CAP_LINE_WIDTH);
		canvas.setLineCap(LINE_CAP_STYLES[lineCapTopIndex]);
		canvas.stroke();
		canvas.restore();

		canvas.save();
		canvas.translate(lineCapX, strokedY1);
		canvas.setStrokeColor(LINE_CAP_COLOR);
		canvas.setLineWidth(LINE_CAP_LINE_WIDTH);
		canvas.setLineCap(LINE_CAP_STYLES[lineCapBottomIndex]);
		canvas.stroke();
		canvas.restore();

		/* Composite operation: two overlapping circles per row, the second drawn under a
		 * non-default CompositeOperation instead of a flat color over the first -- see
		 * COMPOSITE_SHAPE_RADIUS's doc comment above for what each row demonstrates. Both rows are
		 * filled shapes with no stroke counterpart, the same kind of exception the dash column
		 * already sets a precedent for -- compositing isn't a fill-vs-stroke concept either. */
		canvas.save();
		canvas.translate(compositeX, filledY1);
		canvas.beginPath();
		canvas.arc(-COMPOSITE_SHAPE_OFFSET, 0.0f, COMPOSITE_SHAPE_RADIUS, 0.0f, 2.0f * gl2d::PI);
		canvas.closePath();
		canvas.setFillColor(COMPOSITE_BASE_COLOR);
		canvas.fill();
		canvas.beginPath();
		canvas.arc(COMPOSITE_SHAPE_OFFSET, 0.0f, COMPOSITE_SHAPE_RADIUS, 0.0f, 2.0f * gl2d::PI);
		canvas.closePath();
		canvas.setFillColor(COMPOSITE_LIGHTER_COLOR);
		canvas.setGlobalCompositeOperation(gl2d::CompositeOperation::Lighter);
		canvas.fill();
		canvas.restore();

		canvas.save();
		canvas.translate(compositeX, strokedY1);
		canvas.beginPath();
		canvas.arc(-COMPOSITE_SHAPE_OFFSET, 0.0f, COMPOSITE_SHAPE_RADIUS, 0.0f, 2.0f * gl2d::PI);
		canvas.closePath();
		canvas.setFillColor(COMPOSITE_BASE_COLOR);
		canvas.fill();
		canvas.beginPath();
		canvas.arc(COMPOSITE_SHAPE_OFFSET, 0.0f, COMPOSITE_SHAPE_RADIUS, 0.0f, 2.0f * gl2d::PI);
		canvas.closePath();
		canvas.setFillColor(COMPOSITE_MULTIPLY_COLOR);
		canvas.setGlobalCompositeOperation(gl2d::CompositeOperation::Multiply);
		canvas.fill();
		canvas.restore();

		/* Text alignment: an anchor dot marks the same local-space point (0, 0) in both rows; the
		 * string drawn against it names the textAlign/textBaseline pair positioning it, so the
		 * text is its own caption. Left/Alphabetic (the top row, and the only option before these
		 * properties existed) anchors the string's bottom-left corner to the dot; Center/Middle
		 * (the bottom row) centers the string directly over it instead -- a common "centered
		 * label" need Left/Alphabetic can't reach at all. */
		canvas.save();
		canvas.translate(textAlignX, filledY1);
		canvas.setTextAlign(gl2d::TextAlign::Left);
		canvas.setTextBaseline(gl2d::TextBaseline::Alphabetic);
		canvas.setCharacterSize(TEXT_ALIGN_CHARACTER_SIZE);
		canvas.setFillColor(STROKE_COLOR);
		canvas.fillText("Left", 0.0f, 0.0f);
		canvas.beginPath();
		canvas.arc(0.0f, 0.0f, TEXT_ALIGN_ANCHOR_RADIUS, 0.0f, 2.0f * gl2d::PI);
		canvas.closePath();
		canvas.setFillColor(TEXT_ALIGN_ANCHOR_COLOR);
		canvas.fill();
		canvas.restore();

		canvas.save();
		canvas.translate(textAlignX, strokedY1);
		canvas.setTextAlign(gl2d::TextAlign::Center);
		canvas.setTextBaseline(gl2d::TextBaseline::Middle);
		canvas.setCharacterSize(TEXT_ALIGN_CHARACTER_SIZE);
		canvas.setFillColor(STROKE_COLOR);
		canvas.fillText("Center", 0.0f, 0.0f);
		canvas.beginPath();
		canvas.arc(0.0f, 0.0f, TEXT_ALIGN_ANCHOR_RADIUS, 0.0f, 2.0f * gl2d::PI);
		canvas.closePath();
		canvas.setFillColor(TEXT_ALIGN_ANCHOR_COLOR);
		canvas.fill();
		canvas.restore();

		/* Stroke text: strokeText() alone (top row) versus strokeText() immediately followed by
		 * fillText() at the same anchor (bottom row) -- see this file's top-of-file documentation
		 * for what each row demonstrates. Both rows center on their column's local origin the same
		 * way the text alignment column does, and both pulse their line width through the same
		 * strokePulse-derived value the circle column's stroke uses. */
		canvas.save();
		canvas.translate(strokeTextX, filledY1);
		canvas.setTextAlign(gl2d::TextAlign::Center);
		canvas.setTextBaseline(gl2d::TextBaseline::Middle);
		canvas.setCharacterSize(STROKE_TEXT_CHARACTER_SIZE);
		canvas.setStrokeColor(STROKE_TEXT_OUTLINE_COLOR);
		canvas.setLineWidth(pulsingStrokeWidth);
		canvas.strokeText("Solid", 0.0f, 0.0f);
		canvas.restore();

		canvas.save();
		canvas.translate(strokeTextX, strokedY1);
		canvas.setTextAlign(gl2d::TextAlign::Center);
		canvas.setTextBaseline(gl2d::TextBaseline::Middle);
		canvas.setCharacterSize(STROKE_TEXT_CHARACTER_SIZE);
		canvas.setStrokeColor(STROKE_TEXT_OUTLINE_COLOR);
		canvas.setLineWidth(pulsingStrokeWidth);
		canvas.strokeText("Outline", 0.0f, 0.0f);
		canvas.setFillColor(STROKE_TEXT_FILL_COLOR);
		canvas.fillText("Outline", 0.0f, 0.0f);
		canvas.restore();

		/* Labels: one fillText() per column, centered under its x via measureText() rather than a
		 * hardcoded offset -- font and character size were set once, outside the loop, since neither
		 * changes frame to frame. */
		canvas.setFillColor(LABEL_COLOR);
		for (std::size_t i = 0; i < SHAPE_COUNT; ++i) {
			float width = canvas.measureText(labels[i]).width;
			canvas.fillText(labels[i], labelXs[i] - width * 0.5f, labelYs[i]);
		}

		canvas.fillText(antialiasingEnabled ? "Antialiasing: ON (Space to toggle)"
				: "Antialiasing: OFF (Space to toggle)", PANEL_MARGIN, PANEL_MARGIN);

		window.display();
	}

	return 0;
}
