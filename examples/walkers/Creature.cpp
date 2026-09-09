#include "Creature.hpp"
#include "Vec2Math.hpp"

#include <cmath>

namespace walkers {

namespace {

const gl2d::Vec2 GRAVITY(0.0f, 900.0f);
constexpr float VERLET_DAMPING = 0.995f;
constexpr float GROUND_FRICTION_RETAIN = 0.9f;
constexpr int CONSTRAINT_ITERATIONS = 6;

} /* namespace */

void Creature::reset(const Genome& newGenome, const gl2d::Vec2& newSpawnPosition) {
	genome = newGenome;
	spawnPosition = newSpawnPosition;
	referencePosition = newSpawnPosition;
	settled = false;

	nodes.resize(genome.nodes.size());
	for (std::size_t i = 0; i < genome.nodes.size(); ++i) {
		gl2d::Vec2 worldPosition = spawnPosition + genome.nodes[i].position;
		nodes[i].position = worldPosition;
		nodes[i].previousPosition = worldPosition;
	}
}

void Creature::step(float dt, float simTime, float groundY) {
	for (PhysicsNode& node : nodes) {
		gl2d::Vec2 velocity = (node.position - node.previousPosition) * VERLET_DAMPING;
		gl2d::Vec2 newPosition = node.position + velocity + GRAVITY * (dt * dt);
		node.previousPosition = node.position;
		node.position = newPosition;
	}

	for (int iteration = 0; iteration < CONSTRAINT_ITERATIONS; ++iteration) {
		for (const MuscleGene& muscle : genome.muscles) {
			PhysicsNode& a = nodes[muscle.nodeA];
			PhysicsNode& b = nodes[muscle.nodeB];

			float targetLength = muscle.baseLength * (1.0f
					+ muscle.amplitude * std::sin(2.0f * gl2d::PI * muscle.frequency * simTime + muscle.phase));

			gl2d::Vec2 delta = b.position - a.position;
			float currentLength = length(delta);
			if (currentLength > 1e-5f) {
				float difference = (currentLength - targetLength) / currentLength;
				gl2d::Vec2 correction = delta * (difference * 0.5f);
				a.position = a.position + correction;
				b.position = b.position - correction;
			}
		}

		for (PhysicsNode& node : nodes) {
			if (node.position.y > groundY) {
				gl2d::Vec2 velocity = node.position - node.previousPosition;
				node.position.y = groundY;
				velocity.x *= GROUND_FRICTION_RETAIN;
				velocity.y = 0.0f;
				node.previousPosition = node.position - velocity;
			}
		}
	}

	if (!settled && simTime >= SETTLE_DURATION) {
		referencePosition = centroid();
		settled = true;
	}
}

gl2d::Vec2 Creature::centroid() const {
	gl2d::Vec2 sum(0.0f, 0.0f);
	for (const PhysicsNode& node : nodes) {
		sum = sum + node.position;
	}
	if (nodes.empty()) {
		return sum;
	}
	return sum * (1.0f / static_cast<float>(nodes.size()));
}

float Creature::distanceTraveled() const {
	return centroid().x - referencePosition.x;
}

const Genome& Creature::getGenome() const {
	return genome;
}

const gl2d::Vec2& Creature::getNodePosition(std::size_t index) const {
	return nodes[index].position;
}

} /* namespace walkers */
