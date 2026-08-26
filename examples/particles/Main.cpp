#include "gl2d/Gl2d.hpp"

#include <algorithm>
#include <cstdint>
#include <optional>
#include <random>
#include <vector>

namespace {

constexpr float GRAVITY = 500.0f;
constexpr float PARTICLES_PER_SECOND = 300.0f;
constexpr std::size_t MAX_PARTICLES = 6000;

struct Particle {
	gl2d::Vec2 position;
	gl2d::Vec2 velocity;
	float age = 0.0f;
	float lifetime;
	float radius;
	gl2d::Color color;
};

/**
 * Fountain of particles emitted upward from a fixed point: gravity arcs them back down and their
 * alpha fades out linearly over their lifetime, drawn with standard alpha blending.
 */
class ParticleEmitter {
public:
	explicit ParticleEmitter(const gl2d::Vec2& emitterPosition) :
			position(emitterPosition), shape(1.0f, 12), random(std::random_device{}()) {
	}

	void update(float dt) {
		spawnAccumulator += PARTICLES_PER_SECOND * dt;
		while (spawnAccumulator >= 1.0f && particles.size() < MAX_PARTICLES) {
			spawn();
			spawnAccumulator -= 1.0f;
		}

		for (Particle& particle : particles) {
			/* Rises first (negative y is up), then gravity pulls it back down over its lifetime. */
			particle.velocity.y += GRAVITY * dt;
			particle.position = particle.position + particle.velocity * dt;
			particle.age += dt;
		}

		particles.erase(std::remove_if(particles.begin(), particles.end(),
				[](const Particle& particle) { return particle.age >= particle.lifetime; }),
				particles.end());
	}

	void draw(gl2d::RenderWindow& window) {
		for (const Particle& particle : particles) {
			float remainingLifeRatio = 1.0f - particle.age / particle.lifetime;

			gl2d::Color fadedColor = particle.color;
			fadedColor.a = static_cast<uint8_t>(static_cast<float>(particle.color.a) * remainingLifeRatio);

			shape.setOrigin(gl2d::Vec2(particle.radius, particle.radius));
			shape.setPosition(particle.position);
			shape.setRadius(particle.radius);
			shape.setColor(fadedColor);

			/* Explicit even though it is RenderStates' default, to show off the new
			 * BlendMode-carrying RenderStates constructor. */
			window.draw(shape, gl2d::BlendMode::ALPHA);
		}
	}

private:
	void spawn() {
		std::uniform_real_distribution<float> horizontalSpeedRange(-50.0f, 50.0f);
		std::uniform_real_distribution<float> verticalSpeedRange(-380.0f, -260.0f);
		std::uniform_real_distribution<float> lifetimeRange(1.2f, 2.2f);
		std::uniform_real_distribution<float> radiusRange(3.0f, 7.0f);
		std::uniform_real_distribution<float> hueRange(0.0f, 1.0f);

		Particle particle;
		particle.position = position;
		particle.velocity = gl2d::Vec2(horizontalSpeedRange(random), verticalSpeedRange(random));
		particle.lifetime = lifetimeRange(random);
		particle.radius = radiusRange(random);
		particle.color = emberColor(hueRange(random));

		particles.push_back(particle);
	}

	/**
	 * Warm color ramp from pale yellow (t = 0) to deep red-orange (t = 1), for an ember/fire look.
	 */
	static gl2d::Color emberColor(float t) {
		return gl2d::Color(255, static_cast<uint8_t>(200.0f * (1.0f - t) + 40.0f * t),
				static_cast<uint8_t>(80.0f * (1.0f - t)));
	}

	gl2d::Vec2 position;
	std::vector<Particle> particles;
	gl2d::CircleShape shape;
	std::mt19937 random;
	float spawnAccumulator = 0.0f;
};

} /* namespace */

int main() {
	gl2d::WindowProps windowProps("gl2d particles", 1280, 720);
	gl2d::RenderWindow window(windowProps);

	gl2d::Vec2 center(static_cast<float>(window.getWidth()) / 2.0f, static_cast<float>(window.getHeight()) / 2.0f);
	ParticleEmitter emitter(center);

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

		emitter.update(dt);

		window.clear(gl2d::Color(15, 15, 20));
		emitter.draw(window);
		window.display();
	}

	return 0;
}
