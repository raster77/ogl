#include "gl2d/Gl2d.hpp"

#include <array>
#include <cmath>
#include <optional>

/*
 * Demonstrates Transformable::setParent/getGlobalTransform: four tentacles, each a chain of five
 * RectangleShape segments, radiate from one spinning, drifting hub. Every segment only ever sets
 * its OWN local rotation relative to its immediate parent -- setParent(&previousSegment) is what
 * turns a stack of small local wiggles into a sweeping tentacle motion, without this example ever
 * computing a world-space angle or position by hand. Moving or spinning the hub carries every
 * tentacle along with it "for free": no segment knows where it ends up on screen, only how it is
 * angled relative to the one before it.
 *
 * Each segment's local origin sits at its "shoulder" (0, half-thickness) rather than its center, so
 * rotating it pivots around the joint connecting it to its parent -- the same origin trick
 * RectangleShape's outline offset in draw() relies on, just applied to build a kinematic chain
 * instead of a border.
 */

namespace {

constexpr int TENTACLE_COUNT = 4;
constexpr int SEGMENT_COUNT = 5;

constexpr float SEGMENT_LENGTH = 48.0f;
constexpr float SEGMENT_THICKNESS = 14.0f;
constexpr float TIP_RADIUS = 9.0f;
constexpr float HUB_SIZE = 36.0f;

constexpr float HUB_SPIN_DEGREES_PER_SECOND = 16.0f;
constexpr float HUB_ORBIT_RADIUS = 90.0f;
constexpr float HUB_ORBIT_RADIANS_PER_SECOND = 0.6f;

constexpr float ROOT_SWAY_DEGREES = 12.0f;
constexpr float BEND_AMPLITUDE_DEGREES = 26.0f;
constexpr float WAVE_SPEED = 2.4f;

constexpr gl2d::Color BACKGROUND_COLOR(12, 12, 18);
constexpr gl2d::Color HUB_COLOR(230, 230, 230);
constexpr std::array<gl2d::Color, TENTACLE_COUNT> TENTACLE_COLORS = { gl2d::Color(51, 153, 230),
	gl2d::Color(76, 230, 102), gl2d::Color(235, 200, 60), gl2d::Color(230, 90, 230) };

/**
 * One kinematic chain: SEGMENT_COUNT rectangles, each parented to the previous one (the first to
 * the shared hub), plus a circle marking the tip parented to the last segment. baseAngle is the
 * chain's resting direction around the hub, in degrees.
 */
struct Tentacle {
	std::array<gl2d::RectangleShape, SEGMENT_COUNT> segments;
	gl2d::CircleShape tip;
	float baseAngle = 0.0f;
};

} /* namespace */

int main() {
	gl2d::WindowProps windowProps("gl2d nested transforms", 1280, 720);
	gl2d::RenderWindow window(windowProps);

	gl2d::Vec2 windowSize(static_cast<float>(window.getWidth()), static_cast<float>(window.getHeight()));
	gl2d::Vec2 center = windowSize * 0.5f;

	gl2d::RectangleShape hub(gl2d::Vec2(HUB_SIZE, HUB_SIZE));
	hub.setOrigin(gl2d::Vec2(HUB_SIZE, HUB_SIZE) * 0.5f);
	hub.setColor(HUB_COLOR);

	/* Declared once and never resized: setParent stores a non-owning pointer to the parent object, so
	 * every segment must stay put in memory for the tentacle's lifetime -- a std::vector that grew
	 * after wiring the chain up would invalidate every parent pointer into it. A fixed-size std::array
	 * sidesteps the question entirely. */
	std::array<Tentacle, TENTACLE_COUNT> tentacles;

	for (int t = 0; t < TENTACLE_COUNT; ++t) {
		Tentacle& tentacle = tentacles[static_cast<std::size_t>(t)];
		tentacle.baseAngle = 360.0f / static_cast<float>(TENTACLE_COUNT) * static_cast<float>(t);

		const gl2d::Transformable* previous = &hub;
		for (int s = 0; s < SEGMENT_COUNT; ++s) {
			gl2d::RectangleShape& segment = tentacle.segments[static_cast<std::size_t>(s)];
			segment.setSize(gl2d::Vec2(SEGMENT_LENGTH, SEGMENT_THICKNESS));
			segment.setOrigin(gl2d::Vec2(0.0f, SEGMENT_THICKNESS * 0.5f));
			segment.setColor(TENTACLE_COLORS[static_cast<std::size_t>(t)]);
			segment.setParent(previous);

			/* The first segment starts right on the hub's own origin (its default local position,
			 * (0, 0)); every later one starts at the tip of the one before it, in THAT segment's local
			 * space -- (SEGMENT_LENGTH, 0) is "at the far end of a segment of this length", regardless
			 * of however that segment ends up oriented once its ancestors' transforms are applied. */
			if (s > 0) {
				segment.setPosition(gl2d::Vec2(SEGMENT_LENGTH, 0.0f));
			}

			previous = &segment;
		}

		tentacle.tip.setRadius(TIP_RADIUS);
		tentacle.tip.setOrigin(gl2d::Vec2(TIP_RADIUS, TIP_RADIUS));
		tentacle.tip.setColor(gl2d::Color::WHITE);
		tentacle.tip.setParent(previous);
		tentacle.tip.setPosition(gl2d::Vec2(SEGMENT_LENGTH, 0.0f));
	}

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

		/* Only the hub's own position/rotation change here -- every tentacle follows because each
		 * chain's first segment is parented to it, not because anything below recomputes where the
		 * hub is. */
		gl2d::Vec2 orbitOffset(std::cos(time * HUB_ORBIT_RADIANS_PER_SECOND),
				std::sin(time * HUB_ORBIT_RADIANS_PER_SECOND));
		hub.setPosition(center + orbitOffset * HUB_ORBIT_RADIUS);
		hub.setRotation(time * HUB_SPIN_DEGREES_PER_SECOND);

		for (int t = 0; t < TENTACLE_COUNT; ++t) {
			Tentacle& tentacle = tentacles[static_cast<std::size_t>(t)];

			for (int s = 0; s < SEGMENT_COUNT; ++s) {
				float phase = static_cast<float>(t) * 1.7f + static_cast<float>(s) * 0.9f;
				float wave = std::sin(time * WAVE_SPEED + phase);

				/* The root segment sways gently around the chain's resting direction; every segment
				 * after it bends relative to its own parent instead, which is what lets the same small
				 * per-segment rotation compound into a sweeping tip motion once every ancestor's
				 * transform is folded in by getGlobalTransform(). */
				float rotationDegrees = (s == 0) ? tentacle.baseAngle + wave * ROOT_SWAY_DEGREES
													: wave * BEND_AMPLITUDE_DEGREES;
				tentacle.segments[static_cast<std::size_t>(s)].setRotation(rotationDegrees);
			}
		}

		window.clear(BACKGROUND_COLOR);

		window.draw(hub);
		for (const Tentacle& tentacle : tentacles) {
			for (const gl2d::RectangleShape& segment : tentacle.segments) {
				window.draw(segment);
			}
			window.draw(tentacle.tip);
		}

		window.display();
	}

	return 0;
}
