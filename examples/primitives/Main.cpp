#include "gl2d/Gl2d.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
#include <random>
#include <vector>

/*
 * Shows gl2d::PrimitiveArray covering all six PrimitiveTypes, each for a use raw geometry actually
 * suits: a faint background grid and a starfield (Lines/Points, built once since neither moves), a
 * spinning, bouncing pentagon whose fill and wireframe are two PrimitiveArrays sharing one set of
 * local corners (TriangleFan/LineStrip -- the fan is built exactly like RenderWindow::drawCircle
 * builds a circle's fan internally, just with a shape CircleShape can't express and a color that
 * varies per corner instead of one flat fill), a static rainbow legend bar (TriangleStrip), and a
 * spark flashed at each wall bounce (Triangles) -- a lightweight debug marker rebuilt every frame
 * from how many are still fading, the same way the particles example ages and prunes its particles.
 */

namespace {

constexpr int POLYGON_SIDES = 5;
constexpr float POLYGON_RADIUS = 45.0f;
constexpr float POLYGON_SPEED = 220.0f;
constexpr float POLYGON_SPIN_DEGREES_PER_SECOND = 90.0f;
constexpr float GRID_SPACING = 64.0f;
constexpr int STAR_COUNT = 200;
constexpr float SPARK_LIFETIME = 0.4f;

/**
 * Rainbow hue ramp for t in [0, 1), used to color the polygon's rim and the legend bar per vertex.
 */
gl2d::Color rainbow(float t) {
	float angle = t * 2.0f * gl2d::PI;
	float r = std::sin(angle) * 0.5f + 0.5f;
	float g = std::sin(angle + 2.094f) * 0.5f + 0.5f;
	float b = std::sin(angle + 4.188f) * 0.5f + 0.5f;
	return gl2d::Color(static_cast<uint8_t>(r * 255.0f), static_cast<uint8_t>(g * 255.0f),
			static_cast<uint8_t>(b * 255.0f));
}

/**
 * A four-pointed spark flashed where the polygon hits a wall, fading out over SPARK_LIFETIME --
 * rebuilt into the shared Triangles PrimitiveArray every frame, the way the particles example
 * rebuilds its emitter's shapes from live Particle state.
 */
struct Spark {
	gl2d::Vec2 position;
	float rotationDegrees;
	float age = 0.0f;
};

} /* namespace */

int main() {
	gl2d::WindowProps windowProps("gl2d primitives", 1280, 720);
	gl2d::RenderWindow window(windowProps);

	gl2d::Vec2 windowSize(static_cast<float>(window.getWidth()), static_cast<float>(window.getHeight()));

	std::mt19937 random(std::random_device{}());

	/* Built once: neither moves, so rebuilding them per frame would just waste CPU. A resized window
	 * would need these rebuilt at the new size, same caveat as rendertexture's sceneTexture. */
	gl2d::PrimitiveArray grid(gl2d::PrimitiveType::Lines);
	gl2d::Color gridColor(255, 255, 255, 18);
	for (float x = 0.0f; x <= windowSize.x; x += GRID_SPACING) {
		grid.append(gl2d::Vertex(gl2d::Vec2(x, 0.0f), gridColor));
		grid.append(gl2d::Vertex(gl2d::Vec2(x, windowSize.y), gridColor));
	}
	for (float y = 0.0f; y <= windowSize.y; y += GRID_SPACING) {
		grid.append(gl2d::Vertex(gl2d::Vec2(0.0f, y), gridColor));
		grid.append(gl2d::Vertex(gl2d::Vec2(windowSize.x, y), gridColor));
	}

	gl2d::PrimitiveArray starfield(gl2d::PrimitiveType::Points);
	std::uniform_real_distribution<float> starXRange(0.0f, windowSize.x);
	std::uniform_real_distribution<float> starYRange(0.0f, windowSize.y);
	std::uniform_int_distribution<int> starBrightnessRange(60, 200);
	for (int i = 0; i < STAR_COUNT; ++i) {
		uint8_t brightness = static_cast<uint8_t>(starBrightnessRange(random));
		starfield.append(gl2d::Vertex(gl2d::Vec2(starXRange(random), starYRange(random)),
				gl2d::Color(brightness, brightness, brightness)));
	}

	constexpr int GRADIENT_SEGMENTS = 24;
	constexpr float GRADIENT_WIDTH = 360.0f;
	constexpr float GRADIENT_HEIGHT = 22.0f;
	gl2d::Vec2 gradientOrigin(40.0f, windowSize.y - 60.0f);
	gl2d::PrimitiveArray legendBar(gl2d::PrimitiveType::TriangleStrip);
	for (int i = 0; i <= GRADIENT_SEGMENTS; ++i) {
		float t = static_cast<float>(i) / static_cast<float>(GRADIENT_SEGMENTS);
		float x = gradientOrigin.x + t * GRADIENT_WIDTH;
		gl2d::Color color = rainbow(t);
		legendBar.append(gl2d::Vertex(gl2d::Vec2(x, gradientOrigin.y), color));
		legendBar.append(gl2d::Vertex(gl2d::Vec2(x, gradientOrigin.y + GRADIENT_HEIGHT), color));
	}

	/* The pentagon's local corners, shared by its filled fan and its wireframe outline so the two
	 * can never drift apart -- the same reasoning RenderWindow::buildQuadVertices is shared for. */
	std::vector<gl2d::Vec2> polygonCorners(POLYGON_SIDES);
	for (int i = 0; i < POLYGON_SIDES; ++i) {
		float angle = gl2d::toRadians(360.0f * static_cast<float>(i) / static_cast<float>(POLYGON_SIDES) - 90.0f);
		polygonCorners[i] = gl2d::Vec2(std::cos(angle), std::sin(angle)) * POLYGON_RADIUS;
	}

	gl2d::PrimitiveArray polygonFill(gl2d::PrimitiveType::TriangleFan);
	polygonFill.append(gl2d::Vertex(gl2d::Vec2(0.0f, 0.0f), gl2d::Color(235, 235, 235)));
	for (int i = 0; i <= POLYGON_SIDES; ++i) {
		polygonFill.append(gl2d::Vertex(polygonCorners[static_cast<std::size_t>(i) % polygonCorners.size()],
				rainbow(static_cast<float>(i % POLYGON_SIDES) / static_cast<float>(POLYGON_SIDES))));
	}

	gl2d::PrimitiveArray polygonOutline(gl2d::PrimitiveType::LineStrip);
	for (int i = 0; i <= POLYGON_SIDES; ++i) {
		polygonOutline.append(gl2d::Vertex(
				polygonCorners[static_cast<std::size_t>(i) % polygonCorners.size()], gl2d::Color::WHITE));
	}

	gl2d::PrimitiveArray sparks(gl2d::PrimitiveType::Triangles);
	std::vector<Spark> activeSparks;
	std::uniform_real_distribution<float> sparkAngleRange(0.0f, 360.0f);

	gl2d::Vec2 position = windowSize * 0.5f;
	gl2d::Vec2 velocity(POLYGON_SPEED, POLYGON_SPEED * 0.6f);
	float rotationDegrees = 0.0f;

	gl2d::Clock frameClock;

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

		float dt = frameClock.restart().asSeconds();

		position = position + velocity * dt;
		rotationDegrees += POLYGON_SPIN_DEGREES_PER_SECOND * dt;

		bool bounced = false;
		if (position.x - POLYGON_RADIUS < 0.0f) {
			position.x = POLYGON_RADIUS;
			velocity.x = -velocity.x;
			bounced = true;
		} else if (position.x + POLYGON_RADIUS > windowSize.x) {
			position.x = windowSize.x - POLYGON_RADIUS;
			velocity.x = -velocity.x;
			bounced = true;
		}
		if (position.y - POLYGON_RADIUS < 0.0f) {
			position.y = POLYGON_RADIUS;
			velocity.y = -velocity.y;
			bounced = true;
		} else if (position.y + POLYGON_RADIUS > windowSize.y) {
			position.y = windowSize.y - POLYGON_RADIUS;
			velocity.y = -velocity.y;
			bounced = true;
		}

		if (bounced) {
			activeSparks.push_back(Spark{ position, sparkAngleRange(random) });
		}

		for (Spark& spark : activeSparks) {
			spark.age += dt;
		}
		activeSparks.erase(std::remove_if(activeSparks.begin(), activeSparks.end(),
				[](const Spark& spark) { return spark.age >= SPARK_LIFETIME; }),
				activeSparks.end());

		/* Rebuilt every frame from activeSparks: unlike the grid/starfield/legend above, both how
		 * many sparks exist and their fade change frame to frame. */
		sparks.clear();
		for (const Spark& spark : activeSparks) {
			float remainingLifeRatio = 1.0f - spark.age / SPARK_LIFETIME;
			gl2d::Color color(255, 200, 60, static_cast<uint8_t>(255.0f * remainingLifeRatio));
			float size = 6.0f + 14.0f * remainingLifeRatio;

			for (int wing = 0; wing < 2; ++wing) {
				float angle = gl2d::toRadians(spark.rotationDegrees + static_cast<float>(wing) * 90.0f);
				gl2d::Vec2 direction(std::cos(angle), std::sin(angle));
				gl2d::Vec2 perpendicular(-direction.y, direction.x);

				gl2d::Vec2 tip = spark.position + direction * size;
				gl2d::Vec2 left = spark.position + perpendicular * (size * 0.35f) - direction * (size * 0.2f);
				gl2d::Vec2 right = spark.position - perpendicular * (size * 0.35f) - direction * (size * 0.2f);

				sparks.append(gl2d::Vertex(tip, color));
				sparks.append(gl2d::Vertex(left, color));
				sparks.append(gl2d::Vertex(right, color));
			}
		}

		polygonFill.setPosition(position);
		polygonFill.setRotation(rotationDegrees);
		polygonOutline.setPosition(position);
		polygonOutline.setRotation(rotationDegrees);

		window.clear(gl2d::Color(12, 12, 18));

		window.draw(starfield);
		window.draw(grid);
		window.draw(legendBar);
		window.draw(polygonFill);
		window.draw(polygonOutline);
		window.draw(sparks);

		window.display();
	}

	return 0;
}
