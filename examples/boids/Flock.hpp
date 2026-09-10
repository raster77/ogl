#ifndef FLOCK_HPP_
#define FLOCK_HPP_

#include "WorkerPool.hpp"

#include "gl2d/Math.hpp"
#include "gl2d/PrimitiveArray.hpp"
#include "gl2d/RenderWindow.hpp"

#include <cstddef>
#include <cstdint>
#include <random>
#include <vector>

namespace boids {

/**
 * @brief The world is a square torus of this edge length: a boid that crosses one edge reappears
 * on the opposite edge, so the flock can roam freely with no boundary logic to fight its steering.
 */
constexpr float WORLD_SIZE = 13000.0f;

/**
 * @brief Tunable parameters of the boids simulation. Reynolds' three rules -- separation,
 * alignment and cohesion -- are each weighted here, along with the speed/force limits that make
 * the steering look like autonomous motion rather than a random walk.
 */
struct BoidsConfig {
	/** @brief Caps each boid's speed, in world units per second. */
	float maxSpeed = 110.0f;

	/** @brief Floor on each boid's speed, in world units per second.
	 *
	 * A boid never stops, the way an aircraft cannot: without this floor, a steering force aimed
	 * straight back at a boid does not turn it, it brakes it through zero speed and pushes it out
	 * the other way -- which reads on screen as an instant 180-degree flip, since the triangle is
	 * oriented by its velocity. */
	float minSpeed = 62.0f;

	/** @brief Caps how fast a boid changes speed, in world units per second squared -- the
	 * longitudinal half of the flight model, the throttle. */
	float maxForce = 260.0f;

	/** @brief Caps how fast a boid changes heading, in degrees per second -- the lateral half of
	 * the flight model, the rate of turn.
	 *
	 * With the speeds above this works out to a turning circle of roughly
	 * `maxSpeed / maxTurnRate` = 42 world units, three times a boid's own length, so a reversal
	 * becomes a visible half-circle lasting about 1.2 s rather than a flip. Raise it toward a few
	 * hundred degrees per second for something darting and insect-like; lower it for something
	 * heavier. */
	float maxTurnRate = 150.0f;

	/** @brief How far a boid "sees" for alignment and cohesion, in world units. */
	float perceptionRadius = 95.0f;

	/** @brief The personal-space radius within which boids separate from one another; must not
	 * exceed `perceptionRadius`, which the steering loop relies on to test one radius inside the
	 * other. */
	float separationRadius = 34.0f;

	/** @brief Weight of the separation rule. */
	float separationWeight = 1.7f;

	/** @brief Weight of the alignment rule (match neighbours' heading). */
	float alignmentWeight = 1.0f;

	/** @brief Weight of the cohesion rule (steer toward the group's centre). */
	float cohesionWeight = 1.0f;

	/** @brief Edge length of the isosceles triangle drawn for each boid, in world units. */
	float triangleSize = 14.0f;
};

/**
 * @brief A flock of autonomous agents, each following Reynolds' boids rules.
 *
 * Every frame each boid looks at its neighbours (within `perceptionRadius` for alignment and
 * cohesion, within `separationRadius` for separation), turns each observation into a steering
 * force clamped to `maxForce`, sums the three forces, and integrates it into its velocity -- which
 * is itself clamped to `maxSpeed`. The world wraps on both axes, so a boid that drifts off an edge
 * comes back the other way.
 *
 * Three things shape how the state is stored, all of them for the neighbour search, which is where
 * essentially all of the simulation's time goes:
 *
 * - **A uniform grid**, rebuilt every frame, replaces the all-pairs scan: only the 3x3 block of
 *   cells around a boid can hold anything it can see. See `rebuildGrid`.
 * - **Structure of arrays**: positions and velocities live in four parallel `float` arrays rather
 *   than in one array of boid structs. The inner loop tests distances, so it reads *only* the two
 *   position arrays for most candidates; keeping velocity out of those cache lines means a 64-byte
 *   line carries 16 candidate x-coordinates instead of 4 whole boids, and the run is contiguous,
 *   which is what lets the compiler vectorise the distance test.
 * - **The boids are physically reordered into grid order** by the same counting sort that builds
 *   the grid, so a cell's occupants are a contiguous slice of those arrays and the scan needs no
 *   index indirection at all. The cost is that a boid's index changes from frame to frame, which
 *   is fine here because nothing outside a frame refers to one -- it would not be, if boids
 *   carried identity (a trail, a selection, an id).
 *
 * The steering pass is then a pure function of last frame's state into `steerX`/`steerY`, so it is
 * handed to a `WorkerPool` and split across cores, as is the integration that follows it.
 *
 * What the boids rules produce is a *desired* velocity; `integrateRange` is a second, separate
 * layer that decides how much of that desire a boid is physically able to obey this frame -- a
 * bounded rate of turn and a speed that never drops to zero, so a boid banks around like an
 * aircraft instead of braking and reversing along its own path. Reynolds draws the same line
 * between steering and locomotion, and it is worth keeping: the rules stay pure geometry, and how
 * the creature moves stays one function.
 */
class Flock {
public:
	/**
	 * @brief Builds a flock of `count` boids scattered across the world with random headings.
	 *
	 * @param count Number of agents to create.
	 * @param config Tuning parameters for the steering rules.
	 * @param workerPool Pool the per-frame steering pass is dispatched to; must outlive this flock.
	 */
	Flock(std::size_t count, const BoidsConfig& config, WorkerPool& workerPool);

	/**
	 * @brief Advances every boid by `dt` seconds.
	 *
	 * @param dt Elapsed time, in seconds.
	 */
	void update(float dt);

	/**
	 * @brief Re-scatters the flock with fresh random positions and headings, keeping the same
	 * count and configuration.
	 */
	void reset();

	/**
	 * @brief Returns the tuning parameters currently in force.
	 *
	 * Not necessarily the ones last handed to `setConfig`: that clamps a few of them against each
	 * other, so this is what to read back into an editor.
	 *
	 * @return The active configuration.
	 */
	const BoidsConfig& getConfig() const;

	/**
	 * @brief Replaces the tuning parameters, re-deriving everything cached from them -- squared
	 * radii, the drawn triangle, and the grid's own dimensions when the perception radius moved.
	 *
	 * Cheap enough to call whenever an editor reports a change; only a change in perception radius
	 * large enough to resize the grid costs an allocation.
	 *
	 * @param newConfig Parameters to adopt. `separationRadius` is clamped to `perceptionRadius`
	 * and `minSpeed` to `maxSpeed`, since the simulation relies on both orderings and a live
	 * editor cannot be relied on to respect them.
	 */
	void setConfig(const BoidsConfig& newConfig);

	/**
	 * @brief Resizes the flock and re-scatters it.
	 *
	 * @param count New agent count.
	 */
	void setAgentCount(std::size_t count);

	/**
	 * @brief Chooses whether the per-frame passes are split across the worker pool.
	 *
	 * Exposed so the cost of the split can be compared against the serial path at runtime; the
	 * simulation's results are identical either way.
	 *
	 * @param enabled `true` to dispatch to the pool, `false` to run both passes on the calling
	 * thread.
	 */
	void setParallel(bool enabled);

	/**
	 * @brief Returns whether the per-frame passes are dispatched to the worker pool.
	 *
	 * @return `true` when parallel.
	 */
	bool isParallel() const;

	/**
	 * @brief Draws the whole flock as one triangle list -- a single draw call, whatever the agent
	 * count.
	 *
	 * @param window To draw into.
	 */
	void draw(gl2d::RenderWindow& window);

	/**
	 * @brief Returns how many boids are in the flock.
	 *
	 * @return The agent count.
	 */
	std::size_t size() const;

private:
	/**
	 * @brief Fills every boid with a random position and heading.
	 */
	void scatter();

	/**
	 * @brief Re-derives everything cached from `config`, after it has been set or replaced:
	 * mutually clamps the parameters the simulation assumes ordered, squares the two radii, lays
	 * out the drawn triangle, and sizes the grid.
	 */
	void applyConfig();

	/**
	 * @brief Returns the grid cell a world position falls in.
	 *
	 * @param x World x, expected already wrapped into `[0, WORLD_SIZE)`.
	 * @param y World y, expected already wrapped into `[0, WORLD_SIZE)`.
	 * @return Its flat cell index, in `[0, gridDim * gridDim)`.
	 */
	std::size_t cellIndexOf(float x, float y) const;

	/**
	 * @brief Rebuilds the uniform grid and reorders the flock into grid order.
	 *
	 * Every boid moves every frame, so the grid is rebuilt from scratch rather than updated -- as a
	 * counting sort, which is what keeps it cheap: one pass counting each cell's occupants, a
	 * prefix sum turning those counts into the start offset of each cell's run, and one pass
	 * scattering the boids themselves into scratch arrays that are then swapped in. Two linear
	 * passes, no per-cell container, and no allocation after the first frame.
	 */
	void rebuildGrid();

	/**
	 * @brief Computes the steering force of every boid in `[begin, end)` into `steerX`/`steerY`.
	 *
	 * Reads position and velocity of the whole flock and writes only its own slice of the two
	 * steering arrays, which is what makes it safe to run several ranges at once.
	 *
	 * @param begin First boid index to steer.
	 * @param end One past the last boid index to steer.
	 */
	void computeSteeringRange(std::size_t begin, std::size_t end);

	/**
	 * @brief Integrates the steering forces of every boid in `[begin, end)` into its velocity and
	 * position, clamping speed and wrapping around the world.
	 *
	 * Touches only index `i` of each array, reading no other boid, so ranges are independent.
	 *
	 * @param begin First boid index to integrate.
	 * @param end One past the last boid index to integrate.
	 * @param dt Elapsed time, in seconds.
	 * @param cosMaxTurn Cosine of this frame's maximum turn, `maxTurnRate * dt`.
	 * @param sinMaxTurn Sine of the same angle.
	 */
	void integrateRange(std::size_t begin, std::size_t end, float dt, float cosMaxTurn,
			float sinMaxTurn);

	/**
	 * @brief Turns a desired direction into a steering force: point the boid's max-speed vector at
	 * the direction, subtract its current velocity, and clamp the result to `maxForce`.
	 *
	 * @param directionX Desired direction, x; a zero vector yields zero force.
	 * @param directionY Desired direction, y.
	 * @param currentVelocityX Current velocity of the boid being steered, x.
	 * @param currentVelocityY Current velocity of the boid being steered, y.
	 * @return The clamped steering force.
	 */
	gl2d::Vec2 steerToward(float directionX, float directionY, float currentVelocityX,
			float currentVelocityY) const;

	/**
	 * @brief Wraps a coordinate into `[0, WORLD_SIZE)` so a boid that leaves the world re-enters
	 * the opposite side.
	 *
	 * @param value The world coordinate to wrap.
	 * @return The wrapped coordinate.
	 */
	float wrap(float value) const;

	BoidsConfig config;
	WorkerPool& workers;
	bool parallelEnabled = true;

	/* Squared radii, so the inner loop compares squared distances and never takes a square root --
	 * and the separation weighting, 1/distance along a unit vector, turns out to be exactly the
	 * offset divided by the squared distance, so it does not need one either. */
	float perceptionRadiusSquared;
	float separationRadiusSquared;

	/* Structure of arrays, always kept in grid order by rebuildGrid. */
	std::vector<float> positionX;
	std::vector<float> positionY;
	std::vector<float> velocityX;
	std::vector<float> velocityY;

	/* Destination of the counting sort's scatter pass, swapped with the arrays above once filled.
	 * Members rather than locals so the two sets of buffers are allocated once and then just trade
	 * places, frame after frame. */
	std::vector<float> sortedPositionX;
	std::vector<float> sortedPositionY;
	std::vector<float> sortedVelocityX;
	std::vector<float> sortedVelocityY;

	/* This frame's steering forces, written by computeSteeringRange and consumed by update. */
	std::vector<float> steerX;
	std::vector<float> steerY;

	int gridDim = 3;
	float cellSize = WORLD_SIZE;

	/** @brief Start offset of each cell's run; one entry longer than the cell count, so cell `c`
	 * holds the boids at indices `[cellStart[c], cellStart[c + 1])`. */
	std::vector<uint32_t> cellStart;

	/** @brief Write cursors for the scatter pass; a member only to avoid reallocating one. */
	std::vector<uint32_t> cellCursor;

	/** @brief Each boid's cell, filled by the counting pass and consumed by the scatter pass. */
	std::vector<uint32_t> boidCell;

	/** @brief The whole flock as one triangle list, so drawing it is a single draw call. */
	gl2d::PrimitiveArray geometry{gl2d::PrimitiveType::Triangles};

	/** @brief Local geometry of one boid: nose on +X, two tail corners behind the local origin. */
	gl2d::Vec2 triangle[3];

	std::mt19937 rng{std::random_device{}()};
};

} /* namespace boids */

#endif /* FLOCK_HPP_ */
