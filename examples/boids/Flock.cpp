#include "Flock.hpp"

#include "gl2d/Color.hpp"
#include "gl2d/Vertex.hpp"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <limits>

namespace boids {

namespace {

/**
 * @brief Below this squared distance a candidate is treated as the boid itself (or as sitting
 * exactly on top of it, which has no direction to steer along either) and skipped. It replaces an
 * explicit self-index test: the boid is always in its own cell, and this is the only candidate at
 * distance zero from it.
 */
constexpr float MIN_DISTANCE_SQUARED = 1e-12f;

/**
 * @brief Item count below which `update` runs the steering pass on the calling thread instead of
 * splitting it. Waking the pool and waiting for it back costs a few microseconds, so a flock this
 * small is faster left alone.
 */
constexpr std::size_t PARALLEL_THRESHOLD = 2000;

} /* namespace */

Flock::Flock(std::size_t count, const BoidsConfig& config, WorkerPool& workerPool) :
		config(config), workers(workerPool), perceptionRadiusSquared(0.0f),
		separationRadiusSquared(0.0f) {
	applyConfig();
	setAgentCount(count);
}

void Flock::applyConfig() {
	/* Clamped against each other rather than asserted: these come from a live editor, which can
	 * put them in any order at any moment. Order matters here -- every derived value below is
	 * computed from the clamped parameters, never from the raw ones.
	 *
	 * The perception radius is capped at a third of the world first: the neighbour search reads a
	 * 3x3 block of cells, which only covers the radius while a cell is at least that wide, and
	 * only visits nine distinct cells while the grid is at least three cells across. Past that cap
	 * the two requirements contradict each other, and neighbours would go silently missing. */
	config.perceptionRadius = std::clamp(config.perceptionRadius, 1.0f, WORLD_SIZE / 3.0f);
	config.separationRadius = std::min(config.separationRadius, config.perceptionRadius);
	/* The flight model would have no envelope left if the floor on speed rose above the ceiling. */
	config.minSpeed = std::min(config.minSpeed, config.maxSpeed);

	perceptionRadiusSquared = config.perceptionRadius * config.perceptionRadius;
	separationRadiusSquared = config.separationRadius * config.separationRadius;

	triangle[0] = gl2d::Vec2(config.triangleSize, 0.0f);
	triangle[1] = gl2d::Vec2(-config.triangleSize * 0.6f, config.triangleSize * 0.45f);
	triangle[2] = gl2d::Vec2(-config.triangleSize * 0.6f, -config.triangleSize * 0.45f);

	/* Rounding the division down makes the cell slightly *larger* than the perception radius,
	 * never smaller -- which is the direction that keeps the 3x3 block sufficient. */
	int newGridDim = std::max(3, static_cast<int>(WORLD_SIZE / config.perceptionRadius));
	if (newGridDim != gridDim || cellStart.empty()) {
		gridDim = newGridDim;
		cellStart.assign(static_cast<std::size_t>(gridDim) * gridDim + 1, 0);
		cellCursor.resize(cellStart.size());
	}
	cellSize = WORLD_SIZE / static_cast<float>(gridDim);

	assert(cellSize >= config.perceptionRadius && "a grid cell must cover the perception radius");
}

const BoidsConfig& Flock::getConfig() const {
	return config;
}

void Flock::setConfig(const BoidsConfig& newConfig) {
	config = newConfig;
	applyConfig();
}

void Flock::setAgentCount(std::size_t count) {
	positionX.resize(count);
	positionY.resize(count);
	velocityX.resize(count);
	velocityY.resize(count);
	sortedPositionX.resize(count);
	sortedPositionY.resize(count);
	sortedVelocityX.resize(count);
	sortedVelocityY.resize(count);
	steerX.resize(count);
	steerY.resize(count);
	boidCell.resize(count);

	scatter();
}

void Flock::setParallel(bool enabled) {
	parallelEnabled = enabled;
}

bool Flock::isParallel() const {
	return parallelEnabled;
}

void Flock::scatter() {
	std::uniform_real_distribution<float> worldPos(0.0f, WORLD_SIZE);
	std::uniform_real_distribution<float> heading(0.0f, 2.0f * gl2d::PI);
	std::uniform_real_distribution<float> speedFraction(0.4f, 1.0f);

	for (std::size_t i = 0; i < positionX.size(); ++i) {
		positionX[i] = worldPos(rng);
		positionY[i] = worldPos(rng);

		float headingAngle = heading(rng);
		float speed = config.maxSpeed * speedFraction(rng);
		velocityX[i] = std::cos(headingAngle) * speed;
		velocityY[i] = std::sin(headingAngle) * speed;
	}
}

void Flock::reset() {
	scatter();
}

std::size_t Flock::size() const {
	return positionX.size();
}

float Flock::wrap(float value) const {
	value = std::fmod(value, WORLD_SIZE);
	if (value < 0.0f) {
		value += WORLD_SIZE;
	}
	return value;
}

std::size_t Flock::cellIndexOf(float x, float y) const {
	/* Clamped rather than trusted: `wrap` can land exactly on WORLD_SIZE for a coordinate that was
	 * a hair below zero, which would index one cell past the end of the row. */
	int cellX = std::clamp(static_cast<int>(x / cellSize), 0, gridDim - 1);
	int cellY = std::clamp(static_cast<int>(y / cellSize), 0, gridDim - 1);
	return static_cast<std::size_t>(cellY) * gridDim + cellX;
}

void Flock::rebuildGrid() {
	std::size_t count = positionX.size();

	std::fill(cellStart.begin(), cellStart.end(), 0u);

	for (std::size_t i = 0; i < count; ++i) {
		std::size_t cell = cellIndexOf(positionX[i], positionY[i]);
		boidCell[i] = static_cast<uint32_t>(cell);
		/* Counted into `cell + 1`, so the prefix sum below turns the array straight into start
		 * offsets, with cell `c`'s run bounded by `cellStart[c]` and `cellStart[c + 1]`. */
		++cellStart[cell + 1];
	}

	for (std::size_t c = 1; c < cellStart.size(); ++c) {
		cellStart[c] += cellStart[c - 1];
	}

	std::copy(cellStart.begin(), cellStart.end(), cellCursor.begin());
	for (std::size_t i = 0; i < count; ++i) {
		uint32_t destination = cellCursor[boidCell[i]]++;
		sortedPositionX[destination] = positionX[i];
		sortedPositionY[destination] = positionY[i];
		sortedVelocityX[destination] = velocityX[i];
		sortedVelocityY[destination] = velocityY[i];
	}

	/* Swapped, not copied: the two sets of buffers just trade roles every frame. */
	positionX.swap(sortedPositionX);
	positionY.swap(sortedPositionY);
	velocityX.swap(sortedVelocityX);
	velocityY.swap(sortedVelocityY);
}

gl2d::Vec2 Flock::steerToward(float directionX, float directionY, float currentVelocityX,
		float currentVelocityY) const {
	float length = std::sqrt(directionX * directionX + directionY * directionY);
	if (length < 1e-6f) {
		return gl2d::Vec2();
	}

	float scale = config.maxSpeed / length;
	float desiredX = directionX * scale - currentVelocityX;
	float desiredY = directionY * scale - currentVelocityY;

	float desiredLength = std::sqrt(desiredX * desiredX + desiredY * desiredY);
	if (desiredLength > config.maxForce) {
		float clamp = config.maxForce / desiredLength;
		desiredX *= clamp;
		desiredY *= clamp;
	}

	return gl2d::Vec2(desiredX, desiredY);
}

void Flock::computeSteeringRange(std::size_t begin, std::size_t end) {
	for (std::size_t i = begin; i < end; ++i) {
		float myX = positionX[i];
		float myY = positionY[i];
		float myVelocityX = velocityX[i];
		float myVelocityY = velocityY[i];

		float separationX = 0.0f;
		float separationY = 0.0f;
		float alignmentX = 0.0f;
		float alignmentY = 0.0f;
		float cohesionX = 0.0f;
		float cohesionY = 0.0f;
		int neighbourCount = 0;
		int separationCount = 0;

		std::size_t myCell = cellIndexOf(myX, myY);
		int cellX = static_cast<int>(myCell % static_cast<std::size_t>(gridDim));
		int cellY = static_cast<int>(myCell / static_cast<std::size_t>(gridDim));

		for (int offsetY = -1; offsetY <= 1; ++offsetY) {
			/* Rather than reduce every neighbour's offset modulo the world (a rounding operation
			 * per candidate, in the hottest loop there is), the wrap is applied once per cell: a
			 * cell block that fell off an edge holds boids that are, seen from here, one world
			 * away. Correct precisely because the block is 3x3 on a grid at least 3 cells wide, so
			 * the shifted copy is always the nearest one. */
			int neighbourY = cellY + offsetY;
			float shiftY = 0.0f;
			if (neighbourY < 0) {
				neighbourY += gridDim;
				shiftY = -WORLD_SIZE;
			} else if (neighbourY >= gridDim) {
				neighbourY -= gridDim;
				shiftY = WORLD_SIZE;
			}

			for (int offsetX = -1; offsetX <= 1; ++offsetX) {
				int neighbourX = cellX + offsetX;
				float shiftX = 0.0f;
				if (neighbourX < 0) {
					neighbourX += gridDim;
					shiftX = -WORLD_SIZE;
				} else if (neighbourX >= gridDim) {
					neighbourX -= gridDim;
					shiftX = WORLD_SIZE;
				}

				std::size_t cell = static_cast<std::size_t>(neighbourY) * gridDim + neighbourX;
				uint32_t runEnd = cellStart[cell + 1];

				for (uint32_t j = cellStart[cell]; j < runEnd; ++j) {
					float deltaX = positionX[j] + shiftX - myX;
					float deltaY = positionY[j] + shiftY - myY;
					float distanceSquared = deltaX * deltaX + deltaY * deltaY;

					if (distanceSquared >= perceptionRadiusSquared
							|| distanceSquared < MIN_DISTANCE_SQUARED) {
						continue;
					}

					alignmentX += velocityX[j];
					alignmentY += velocityY[j];
					/* The offset to the neighbour, not its absolute position: averaged, that is
					 * exactly the direction of the group's centre relative to this boid. */
					cohesionX += deltaX;
					cohesionY += deltaY;
					++neighbourCount;

					/* Nested inside the perception test, which the constructor's assert makes
					 * equivalent to testing it independently. Push away from the neighbour, more
					 * strongly the closer it is, so two boids nearly on top of each other barely
					 * nudge apart while a close approach rebounds -- a unit vector away scaled by
					 * 1/distance, which is the offset over the squared distance, square root and
					 * all cancelled out. */
					if (distanceSquared < separationRadiusSquared) {
						float weight = -1.0f / distanceSquared;
						separationX += deltaX * weight;
						separationY += deltaY * weight;
						++separationCount;
					}
				}
			}
		}

		gl2d::Vec2 steer;
		if (separationCount > 0) {
			float inverse = 1.0f / static_cast<float>(separationCount);
			steer = steer
					+ steerToward(separationX * inverse, separationY * inverse, myVelocityX, myVelocityY)
							* config.separationWeight;
		}
		if (neighbourCount > 0) {
			float inverse = 1.0f / static_cast<float>(neighbourCount);
			steer = steer
					+ steerToward(alignmentX * inverse, alignmentY * inverse, myVelocityX, myVelocityY)
							* config.alignmentWeight;
			steer = steer
					+ steerToward(cohesionX * inverse, cohesionY * inverse, myVelocityX, myVelocityY)
							* config.cohesionWeight;
		}

		steerX[i] = steer.x;
		steerY[i] = steer.y;
	}
}

void Flock::integrateRange(std::size_t begin, std::size_t end, float dt, float cosMaxTurn,
		float sinMaxTurn) {
	float maxSpeedChange = config.maxForce * dt;

	for (std::size_t i = begin; i < end; ++i) {
		float currentVelocityX = velocityX[i];
		float currentVelocityY = velocityY[i];
		float currentSpeed = std::sqrt(
				currentVelocityX * currentVelocityX + currentVelocityY * currentVelocityY);

		/* Current heading. The speed floor below guarantees this is well defined from the second
		 * frame on; the fallback only covers a boid built with no velocity at all. */
		float headingX = 1.0f;
		float headingY = 0.0f;
		if (currentSpeed > 1e-6f) {
			headingX = currentVelocityX / currentSpeed;
			headingY = currentVelocityY / currentSpeed;
		}

		/* Where the flocking rules would put this boid if it could move any way it liked. */
		float desiredVelocityX = currentVelocityX + steerX[i] * dt;
		float desiredVelocityY = currentVelocityY + steerY[i] * dt;
		float desiredSpeed = std::sqrt(
				desiredVelocityX * desiredVelocityX + desiredVelocityY * desiredVelocityY);

		float newHeadingX = headingX;
		float newHeadingY = headingY;
		if (desiredSpeed > 1e-6f) {
			float desiredHeadingX = desiredVelocityX / desiredSpeed;
			float desiredHeadingY = desiredVelocityY / desiredSpeed;

			/* Turn toward the desired heading by at most this frame's maximum angle -- without a
			 * single atan2, sine or cosine per boid. The dot product of the two headings is the
			 * cosine of the angle between them, so comparing it against the cosine of the limit
			 * answers "is the target within reach this frame?" directly; the cross product's sign
			 * says which way to rotate. When the target is out of reach, the boid rotates by
			 * exactly the limit, whose cosine and sine were computed once for the whole frame. */
			float alignment = headingX * desiredHeadingX + headingY * desiredHeadingY;
			if (alignment >= cosMaxTurn) {
				newHeadingX = desiredHeadingX;
				newHeadingY = desiredHeadingY;
			} else {
				/* A cross product of exactly zero here means the target is dead astern, with no
				 * side to prefer; `>= 0` breaks the tie toward a left turn rather than leaving the
				 * boid to fly straight forever. */
				float cross = headingX * desiredHeadingY - headingY * desiredHeadingX;
				float turnSin = cross >= 0.0f ? sinMaxTurn : -sinMaxTurn;
				newHeadingX = headingX * cosMaxTurn - headingY * turnSin;
				newHeadingY = headingX * turnSin + headingY * cosMaxTurn;
			}
		}

		/* Throttle: close on the speed the rules asked for, but never faster than `maxForce`
		 * allows and never outside the flight envelope. Clamping the *target* before the rate
		 * limit rather than after keeps a boid from spending frames chasing a speed it may not
		 * hold. */
		float targetSpeed = std::clamp(desiredSpeed, config.minSpeed, config.maxSpeed);
		float speedChange = std::clamp(targetSpeed - currentSpeed, -maxSpeedChange, maxSpeedChange);
		float newSpeed = std::clamp(currentSpeed + speedChange, config.minSpeed, config.maxSpeed);

		velocityX[i] = newHeadingX * newSpeed;
		velocityY[i] = newHeadingY * newSpeed;
		positionX[i] = wrap(positionX[i] + velocityX[i] * dt);
		positionY[i] = wrap(positionY[i] + velocityY[i] * dt);
	}
}

void Flock::update(float dt) {
	/* Serial, and the pass that now caps how much the other two can win: a counting sort is a
	 * chain of dependent reads and writes (the prefix sum especially), so splitting it would mean
	 * per-thread histograms and a merge. Measured at 8000 boids it is 0.07 ms of a 0.40 ms update
	 * -- Amdahl's remainder, worth revisiting only if the other two passes shrink much further. */
	rebuildGrid();

	/* Every boid's steering is computed from the same frozen state before any of it is applied:
	 * integrating as we went would let a boid's neighbours shift mid-pass, making the result
	 * depend on iteration order -- and, here, on how the range happened to be split across
	 * threads. That separation is exactly what makes the pass parallel: it only reads shared
	 * state, and each chunk writes its own slice of steerX/steerY. Measured at 8000 boids:
	 * 1.14 ms serial, 0.28 ms over 8 runners. */
	/* A threshold no flock can reach is how "run it serially" is expressed, rather than a second
	 * code path that could drift away from the parallel one. */
	std::size_t threshold = parallelEnabled ? PARALLEL_THRESHOLD
			: std::numeric_limits<std::size_t>::max();

	workers.dispatch(positionX.size(), threshold, [this](std::size_t begin, std::size_t end) {
		computeSteeringRange(begin, end);
	});

	/* A second dispatch rather than a continuation of the first, because integration writes the
	 * positions the steering pass reads: every chunk of it must finish before any of this starts,
	 * which is precisely what dispatch's join gives. Worth its own synchronisation despite being
	 * the cheaper pass -- an empty dispatch measured 10 us here, against the 0.06 ms the split
	 * saves. It scales less well than the steering pass all the same: it streams four arrays it
	 * reads and writes once each, so it runs into memory bandwidth well before it runs out of
	 * cores. */
	/* The turn limit is the same angle for every boid, so its cosine and sine are computed once
	 * here rather than eight thousand times inside the pass. */
	float maxTurn = config.maxTurnRate * (gl2d::PI / 180.0f) * dt;
	float cosMaxTurn = std::cos(maxTurn);
	float sinMaxTurn = std::sin(maxTurn);

	workers.dispatch(positionX.size(), threshold,
			[this, dt, cosMaxTurn, sinMaxTurn](std::size_t begin, std::size_t end) {
				integrateRange(begin, end, dt, cosMaxTurn, sinMaxTurn);
			});
}

void Flock::draw(gl2d::RenderWindow& window) {
	geometry.resize(positionX.size() * 3);

	for (std::size_t i = 0; i < positionX.size(); ++i) {
		float speed = std::sqrt(velocityX[i] * velocityX[i] + velocityY[i] * velocityY[i]);
		/* Colour encodes speed: slow boids read as deep blue, fast ones warm toward amber, so the
		 * flock's dynamics stay legible at a glance. Mapped over the flight envelope rather than
		 * over [0, maxSpeed]: a boid cannot fly slower than `minSpeed`, so measuring from zero
		 * would leave the whole lower half of the gradient unreachable and wash the flock out. */
		float envelope = std::max(config.maxSpeed - config.minSpeed, 1e-6f);
		float ratio = std::clamp((speed - config.minSpeed) / envelope, 0.0f, 1.0f);
		gl2d::Color color(static_cast<uint8_t>(35.0f + (255.0f - 35.0f) * ratio),
				static_cast<uint8_t>(120.0f + (215.0f - 120.0f) * ratio),
				static_cast<uint8_t>(190.0f + (140.0f - 190.0f) * ratio), 255);

		/* The heading's cosine and sine *are* the normalised velocity, so each triangle is rotated
		 * without an atan2 -> setRotation -> cos/sin round trip. A boid at a standstill has no
		 * heading to read, so it keeps pointing along +X. */
		bool moving = speed > 1e-6f;
		float headingCos = moving ? velocityX[i] / speed : 1.0f;
		float headingSin = moving ? velocityY[i] / speed : 0.0f;

		for (std::size_t v = 0; v < 3; ++v) {
			const gl2d::Vec2& local = triangle[v];
			gl2d::Vec2 world(positionX[i] + local.x * headingCos - local.y * headingSin,
					positionY[i] + local.x * headingSin + local.y * headingCos);
			geometry[i * 3 + v] = gl2d::Vertex(world, color);
		}
	}

	window.draw(geometry);
}

} /* namespace boids */
