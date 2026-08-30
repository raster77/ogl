#include "gl2d/Gl2d.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <optional>
#include <utility>
#include <vector>

/*
 * Shows gl2d::Tween<T> and gl2d::Easing driving three different value types, none of it touching
 * the renderer directly: every square/circle/rectangle here is moved or recolored by reading
 * Tween::getValue() into an ordinary Transformable setter, exactly the pattern Tween.hpp documents.
 *
 * Top row: ten squares, one per Easing curve, bouncing between two Y positions with the same
 * duration -- since Tween has no built-in ping-pong, each one is rebuilt with its start/end swapped
 * the instant isPlaying() goes false, which is also what makes the curves' speed differences legible
 * side by side (a hard loop back to the start would hide them behind a jump cut). Columns are
 * color-grouped by family (gray/blue/green/orange) rather than labeled, the same reason `shapes`
 * stays free of a loaded font.
 *
 * Middle: a shape whose position (Tween<Vec2>) and fill color (Tween<Color>) are tweened together
 * and flipped in lockstep, showing that lerp/Tween work on a vector and a color exactly like a
 * float. It also morphs between a circle and a square as it crosses the path -- gl2d has no built-in
 * morphing shape, so this is a ConvexShape whose points are recomputed every frame by lerp-ing (with
 * the very same gl2d::lerp Tween<Vec2> uses internally) between a circle point and where the same ray
 * exits a square of the same "radius", one gl2d::Vec2 pair per point. The morph ratio is tied to
 * *position* along the path rather than to elapsed time, so it always reads as "circle on the left,
 * square on the right" regardless of how nonlinear the position's easing curve is.
 *
 * Bottom: a single non-looping Tween<float> driven by the keyboard instead of automatically --
 * Space toggles play()/pause(), R calls stop() -- to show the manual side of the API. Notably, Space
 * alone cannot restart it once it reaches the end: play() on a tween already sitting at its final
 * elapsed time re-pauses on the very next update, the same way AnimatedSprite::play() can't revive a
 * finished non-looping animation without a rewind. stop() is the only way back to the start.
 */

namespace {

constexpr float WINDOW_WIDTH = 1280.0f;
constexpr float WINDOW_HEIGHT = 720.0f;

struct EasingSwatch {
	gl2d::Easing easing;
	gl2d::Color color;
};

const std::array<EasingSwatch, 10> EASING_SWATCHES = { {
	{ gl2d::Easing::Linear,     gl2d::Color(200, 200, 200) },
	{ gl2d::Easing::QuadIn,     gl2d::Color(90, 140, 230) },
	{ gl2d::Easing::QuadOut,    gl2d::Color(60, 110, 230) },
	{ gl2d::Easing::QuadInOut,  gl2d::Color(120, 170, 240) },
	{ gl2d::Easing::CubicIn,    gl2d::Color(80, 200, 120) },
	{ gl2d::Easing::CubicOut,   gl2d::Color(50, 170, 90) },
	{ gl2d::Easing::CubicInOut, gl2d::Color(110, 220, 150) },
	{ gl2d::Easing::SineIn,     gl2d::Color(230, 150, 60) },
	{ gl2d::Easing::SineOut,    gl2d::Color(230, 120, 40) },
	{ gl2d::Easing::SineInOut,  gl2d::Color(240, 180, 90) },
} };

constexpr float SWATCH_SIZE = 36.0f;
constexpr float SWATCH_TRACK_TOP = 130.0f;
constexpr float SWATCH_TRACK_BOTTOM = 260.0f;
constexpr float SWATCH_MARGIN = 90.0f;
constexpr gl2d::Time SWATCH_DURATION = gl2d::Time::seconds(1.4f);

constexpr float PATH_Y = 420.0f;
constexpr float PATH_LEFT_X = 160.0f;
constexpr float PATH_RIGHT_X = WINDOW_WIDTH - 160.0f;
constexpr float PATH_RADIUS = 32.0f;
constexpr std::size_t PATH_MORPH_POINT_COUNT = 48;
constexpr gl2d::Time PATH_DURATION = gl2d::Time::seconds(2.0f);
const gl2d::Color PATH_COLOR_A(60, 220, 230);
const gl2d::Color PATH_COLOR_B(230, 60, 200);

constexpr float MANUAL_Y = 600.0f;
constexpr float MANUAL_SIZE = 60.0f;
constexpr gl2d::Time MANUAL_DURATION = gl2d::Time::seconds(1.8f);
const gl2d::Color MANUAL_FILL(235, 200, 60);
const gl2d::Color MANUAL_OUTLINE_PLAYING(90, 230, 120);
const gl2d::Color MANUAL_OUTLINE_PAUSED(140, 140, 140);

/**
 * One bouncing square: bounces between fromY and toY at a fixed x, rebuilding its Tween with the
 * two swapped every time it reaches an end, so it keeps bouncing forever without a hard loop cut.
 */
struct EasingDemo {
	gl2d::RectangleShape square;
	gl2d::Tween<float> tween;
	gl2d::Easing easing;
	float x;
	float fromY;
	float toY;

	EasingDemo(gl2d::Easing easingCurve, const gl2d::Color& color, float xPos) :
			square(gl2d::Vec2(SWATCH_SIZE, SWATCH_SIZE)),
			tween(SWATCH_TRACK_TOP, SWATCH_TRACK_BOTTOM, SWATCH_DURATION, easingCurve),
			easing(easingCurve), x(xPos), fromY(SWATCH_TRACK_TOP), toY(SWATCH_TRACK_BOTTOM) {
		square.setOrigin(gl2d::Vec2(SWATCH_SIZE, SWATCH_SIZE) * 0.5f);
		square.setColor(color);
	}

	void update(gl2d::Time deltaTime) {
		tween.update(deltaTime);
		if (!tween.isPlaying()) {
			std::swap(fromY, toY);
			tween = gl2d::Tween<float>(fromY, toY, SWATCH_DURATION, easing);
		}
		square.setPosition(gl2d::Vec2(x, tween.getValue()));
	}
};

float swatchX(std::size_t index) {
	float spacing = (WINDOW_WIDTH - 2.0f * SWATCH_MARGIN) / static_cast<float>(EASING_SWATCHES.size() - 1);
	return SWATCH_MARGIN + spacing * static_cast<float>(index);
}

/**
 * Points of a regular polygon approximating a circle-to-square morph at ratio t: t == 0 gives a
 * circle of the given radius, t == 1 gives a square whose flat sides sit at that same radius (so its
 * corners bulge out to radius * sqrt(2)). Each point is a plain gl2d::lerp between where the same ray
 * exits the circle and where it exits the square -- the square's boundary distance along a ray at
 * angle theta is radius / max(|cos theta|, |sin theta|), the standard L-infinity-ball formula.
 */
std::vector<gl2d::Vec2> circleToSquarePoints(float radius, float t, std::size_t pointCount) {
	std::vector<gl2d::Vec2> points(pointCount);
	for (std::size_t i = 0; i < pointCount; ++i) {
		float angle = 2.0f * gl2d::PI * static_cast<float>(i) / static_cast<float>(pointCount);
		gl2d::Vec2 direction(std::cos(angle), std::sin(angle));
		gl2d::Vec2 circlePoint = direction * radius;
		float squareDistance = radius / std::max(std::fabs(direction.x), std::fabs(direction.y));
		gl2d::Vec2 squarePoint = direction * squareDistance;
		points[i] = gl2d::lerp(circlePoint, squarePoint, t);
	}
	return points;
}

gl2d::RectangleShape makeTrackPanel(const gl2d::Vec2& center, const gl2d::Vec2& size) {
	gl2d::RectangleShape panel(size);
	panel.setOrigin(size * 0.5f);
	panel.setPosition(center);
	panel.setColor(gl2d::Color(28, 28, 36));
	return panel;
}

} /* namespace */

int main() {
	gl2d::WindowProps windowProps("gl2d tweens", static_cast<int>(WINDOW_WIDTH), static_cast<int>(WINDOW_HEIGHT));
	gl2d::RenderWindow window(windowProps);

	std::array<EasingDemo, EASING_SWATCHES.size()> easingDemos = [] {
		auto build = [](std::size_t index) {
			return EasingDemo(EASING_SWATCHES[index].easing, EASING_SWATCHES[index].color, swatchX(index));
		};

		return std::array<EasingDemo, EASING_SWATCHES.size()> {
			build(0), build(1), build(2), build(3), build(4),
			build(5), build(6), build(7), build(8), build(9),
		};
	}();

	std::array<gl2d::RectangleShape, EASING_SWATCHES.size()> swatchTracks = [] {
		auto build = [](std::size_t index) {
			return makeTrackPanel(gl2d::Vec2(swatchX(index), (SWATCH_TRACK_TOP + SWATCH_TRACK_BOTTOM) * 0.5f),
					gl2d::Vec2(SWATCH_SIZE * 0.5f, SWATCH_TRACK_BOTTOM - SWATCH_TRACK_TOP + SWATCH_SIZE));
		};

		return std::array<gl2d::RectangleShape, EASING_SWATCHES.size()> {
			build(0), build(1), build(2), build(3), build(4),
			build(5), build(6), build(7), build(8), build(9),
		};
	}();

	gl2d::RectangleShape pathTrack = makeTrackPanel(gl2d::Vec2((PATH_LEFT_X + PATH_RIGHT_X) * 0.5f, PATH_Y),
			gl2d::Vec2(PATH_RIGHT_X - PATH_LEFT_X + PATH_RADIUS * 2.0f, PATH_RADIUS * 3.0f));

	/* Points centered on the local origin, per ConvexShape's convention -- setPosition places that
	 * center directly, no setOrigin needed. Point count/positions are overwritten every frame. */
	gl2d::ConvexShape pathShape(PATH_MORPH_POINT_COUNT);

	gl2d::Tween<gl2d::Vec2> pathPositionTween(gl2d::Vec2(PATH_LEFT_X, PATH_Y), gl2d::Vec2(PATH_RIGHT_X, PATH_Y),
			PATH_DURATION, gl2d::Easing::SineInOut);
	gl2d::Tween<gl2d::Color> pathColorTween(PATH_COLOR_A, PATH_COLOR_B, PATH_DURATION, gl2d::Easing::SineInOut);
	bool pathGoingRight = true;

	gl2d::RectangleShape manualTrack = makeTrackPanel(gl2d::Vec2((PATH_LEFT_X + PATH_RIGHT_X) * 0.5f, MANUAL_Y),
			gl2d::Vec2(PATH_RIGHT_X - PATH_LEFT_X + MANUAL_SIZE, MANUAL_SIZE * 0.5f));

	gl2d::RectangleShape manualRect(gl2d::Vec2(MANUAL_SIZE, MANUAL_SIZE));
	manualRect.setOrigin(gl2d::Vec2(MANUAL_SIZE, MANUAL_SIZE) * 0.5f);
	manualRect.setColor(MANUAL_FILL);
	manualRect.setOutlineThickness(4.0f);

	gl2d::Tween<float> manualTween(PATH_LEFT_X, PATH_RIGHT_X, MANUAL_DURATION);

	gl2d::Clock frameClock;

	while (!window.shouldClose()) {
		while (std::optional<gl2d::Event> event = window.pollEvent()) {
			if (event->is<gl2d::Event::Closed>()) {
				window.close();
			} else if (const auto* key = event->getIf<gl2d::Event::KeyPressed>()) {
				if (key->code == gl2d::Keyboard::Key::Escape) {
					window.close();
				} else if (key->code == gl2d::Keyboard::Key::Space) {
					if (manualTween.isPlaying()) {
						manualTween.pause();
					} else {
						manualTween.play();
					}
				} else if (key->code == gl2d::Keyboard::Key::R) {
					manualTween.stop();
				}
			}
		}

		gl2d::Time deltaTime = frameClock.restart();

		for (EasingDemo& demo : easingDemos) {
			demo.update(deltaTime);
		}

		pathPositionTween.update(deltaTime);
		pathColorTween.update(deltaTime);
		if (!pathPositionTween.isPlaying()) {
			pathGoingRight = !pathGoingRight;
			gl2d::Vec2 fromPos = pathGoingRight ? gl2d::Vec2(PATH_LEFT_X, PATH_Y) : gl2d::Vec2(PATH_RIGHT_X, PATH_Y);
			gl2d::Vec2 toPos = pathGoingRight ? gl2d::Vec2(PATH_RIGHT_X, PATH_Y) : gl2d::Vec2(PATH_LEFT_X, PATH_Y);
			pathPositionTween = gl2d::Tween<gl2d::Vec2>(fromPos, toPos, PATH_DURATION, gl2d::Easing::SineInOut);
			gl2d::Color fromColor = pathGoingRight ? PATH_COLOR_A : PATH_COLOR_B;
			gl2d::Color toColor = pathGoingRight ? PATH_COLOR_B : PATH_COLOR_A;
			pathColorTween = gl2d::Tween<gl2d::Color>(fromColor, toColor, PATH_DURATION, gl2d::Easing::SineInOut);
		}
		gl2d::Vec2 pathPosition = pathPositionTween.getValue();
		float morphRatio = std::clamp((pathPosition.x - PATH_LEFT_X) / (PATH_RIGHT_X - PATH_LEFT_X), 0.0f, 1.0f);
		std::vector<gl2d::Vec2> morphPoints = circleToSquarePoints(PATH_RADIUS, morphRatio, PATH_MORPH_POINT_COUNT);
		for (std::size_t i = 0; i < morphPoints.size(); ++i) {
			pathShape.setPoint(i, morphPoints[i]);
		}
		pathShape.setPosition(pathPosition);
		pathShape.setColor(pathColorTween.getValue());

		manualTween.update(deltaTime);
		manualRect.setPosition(gl2d::Vec2(manualTween.getValue(), MANUAL_Y));
		manualRect.setOutlineColor(manualTween.isPlaying() ? MANUAL_OUTLINE_PLAYING : MANUAL_OUTLINE_PAUSED);

		window.clear(gl2d::Color(12, 12, 18));

		for (const gl2d::RectangleShape& track : swatchTracks) {
			window.draw(track);
		}
		window.draw(pathTrack);
		window.draw(manualTrack);

		for (const EasingDemo& demo : easingDemos) {
			window.draw(demo.square);
		}
		window.draw(pathShape);
		window.draw(manualRect);

		window.display();
	}

	return 0;
}
