#ifndef CREATURE_HPP_
#define CREATURE_HPP_

#include "Genetics.hpp"
#include "gl2d/Math.hpp"

#include <cstddef>
#include <vector>

namespace walkers {

/**
 * @brief The physics simulation of one creature: a set of Verlet-integrated point masses driven by
 * its genome's oscillating muscle constraints, colliding with a flat ground line.
 *
 * Deliberately simple physics -- no rigid bodies, no rotational joints/torques -- traded for a
 * genome that can encode arbitrary node/muscle topologies (see `Genome`). A `Creature` owns a copy
 * of the genome it is currently simulating, so it can be reset to a new one every generation without
 * any lifetime dependency on whoever produced it.
 */
class Creature {
public:
	/**
	 * @brief How long a fresh creature ignores its own movement before fitness starts counting.
	 *
	 * A random genome's node layout is not guaranteed to already be a stable resting pose, so the
	 * first moments of a generation are mostly the body falling from wherever it spawned and settling
	 * onto the ground -- without this, `distanceTraveled` would reward whichever direction a body
	 * happens to topple in as much as any muscle-driven locomotion, exactly the kind of degenerate
	 * "walker" these simulations are notorious for evolving. `Population`'s own generation duration is
	 * extended by this same amount, so the post-settle scoring window stays the length it was tuned
	 * for regardless of this constant's value.
	 */
	static constexpr float SETTLE_DURATION = 1.5f;

	/**
	 * @brief Resets this creature to a fresh genome, spawned at rest at a given position.
	 *
	 * @param newGenome Genome to simulate; copied, so the creature owns its own body independently
	 * of wherever the genome came from.
	 * @param spawnPosition World position the genome's local node coordinates are placed relative
	 * to -- typically a point on the creature's ground line.
	 */
	void reset(const Genome& newGenome, const gl2d::Vec2& spawnPosition);

	/**
	 * @brief Advances the physics simulation by one fixed timestep.
	 *
	 * @param dt Timestep, in seconds.
	 * @param simTime Total simulated time since this generation started, driving each muscle's
	 * oscillation phase.
	 * @param groundY World Y coordinate of this creature's ground line.
	 */
	void step(float dt, float simTime, float groundY);

	/**
	 * @brief Gets the average position of every node, used both for camera-following and as the
	 * basis of the fitness function.
	 *
	 * @return The creature's centroid, in world coordinates.
	 */
	gl2d::Vec2 centroid() const;

	/**
	 * @brief Gets how far this creature has walked since it settled onto the ground.
	 *
	 * @return Horizontal distance between the current centroid and the centroid recorded at
	 * `SETTLE_DURATION` (or, before that point is reached, the spawn position); can be negative if
	 * the creature moved backward.
	 */
	float distanceTraveled() const;

	/**
	 * @brief Gets the genome currently being simulated.
	 *
	 * @return The active genome.
	 */
	const Genome& getGenome() const;

	/**
	 * @brief Gets a node's current world position.
	 *
	 * @param index Node index, matching `getGenome().nodes`.
	 * @return The node's simulated position.
	 */
	const gl2d::Vec2& getNodePosition(std::size_t index) const;

private:
	/**
	 * @brief One simulated node: its current and previous position, the two Verlet integration needs
	 * instead of an explicit velocity.
	 */
	struct PhysicsNode {
		gl2d::Vec2 position;
		gl2d::Vec2 previousPosition;
	};

	std::vector<PhysicsNode> nodes;
	Genome genome;
	gl2d::Vec2 spawnPosition;

	/* The origin distanceTraveled measures from -- spawnPosition until SETTLE_DURATION elapses, then
	 * latched to the centroid at that instant. */
	gl2d::Vec2 referencePosition;
	bool settled = false;
};

} /* namespace walkers */

#endif /* CREATURE_HPP_ */
