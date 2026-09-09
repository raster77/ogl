#ifndef POPULATION_HPP_
#define POPULATION_HPP_

#include "Creature.hpp"
#include "Genetics.hpp"
#include "gl2d/Math.hpp"

#include <cstddef>
#include <random>
#include <vector>

namespace walkers {

/**
 * @brief Best and average fitness recorded at the end of one generation, kept for the progress
 * chart.
 */
struct GenerationStats {
	int generation;
	float bestFitness;
	float averageFitness;
};

/**
 * @brief Runs the genetic algorithm loop over a fixed-size population of `Creature`s, each
 * simulated independently in its own horizontal lane -- so no inter-creature collision is ever
 * needed, every lane is just an independent physics simulation.
 *
 * Each generation runs for a fixed simulated duration (extended past `Creature::SETTLE_DURATION`, so
 * fitness -- horizontal distance walked -- is scored over the same window regardless of how long
 * settling takes), after which the population is selected via tournament and reproduced into the
 * next generation by crossover (see `crossover`, a positional combination rather than full
 * NEAT-style innovation tracking) followed by mutation (see `mutate`), and every creature is reset
 * to its new genome.
 */
class Population {
public:
	/**
	 * @brief Builds a population of random creatures, one per lane.
	 *
	 * @param populationSize Number of creatures to simulate in parallel.
	 * @param startX World X coordinate every creature spawns at.
	 * @param firstLaneY World Y coordinate (ground line) of the first lane.
	 * @param laneSpacing Vertical distance between two consecutive lanes' ground lines.
	 */
	Population(std::size_t populationSize, float startX, float firstLaneY, float laneSpacing);

	/**
	 * @brief Advances every creature's physics by one fixed timestep, ending and evolving the
	 * generation once its fixed duration has elapsed.
	 *
	 * @param dt Timestep, in seconds.
	 */
	void update(float dt);

	/**
	 * @brief Discards the current population and starts over from generation 0 with a fresh random
	 * population, clearing the fitness history.
	 */
	void reset();

	/**
	 * @brief Gets the number of creatures being simulated.
	 *
	 * @return The population size.
	 */
	std::size_t size() const;

	/**
	 * @brief Gets one creature.
	 *
	 * @param index Creature index, in `[0, size())`.
	 * @return The creature's current physics state.
	 */
	const Creature& getCreature(std::size_t index) const;

	/**
	 * @brief Gets the index of the creature currently walking the farthest this generation.
	 *
	 * @return The current leader's index.
	 */
	std::size_t getBestIndex() const;

	/**
	 * @brief Gets the current generation number, starting at 0.
	 *
	 * @return The generation count.
	 */
	int getGeneration() const;

	/**
	 * @brief Gets how far into the current generation's fixed duration the simulation is.
	 *
	 * @return Elapsed simulated time this generation, in seconds.
	 */
	float getGenerationElapsed() const;

	/**
	 * @brief Gets the fixed simulated duration of one generation.
	 *
	 * @return The generation duration, in seconds.
	 */
	float getGenerationDuration() const;

	/**
	 * @brief Gets the best fitness recorded across every completed generation.
	 *
	 * @return The best-ever fitness, or `0` before any generation has ended.
	 */
	float getBestFitnessEver() const;

	/**
	 * @brief Gets the best genome found so far -- either the best of a completed generation, or the
	 * current live leader if it is already walking farther than that recorded best.
	 *
	 * @return The best genome to date.
	 */
	const Genome& getBestGenomeSoFar() const;

	/**
	 * @brief Gets the fitness history recorded at the end of every generation so far.
	 *
	 * @return One entry per completed generation, oldest first.
	 */
	const std::vector<GenerationStats>& getHistory() const;

private:
	/**
	 * @brief Scores, selects and mutates the current population into the next generation, then
	 * resets every creature to its new genome.
	 */
	void evolve();

	std::vector<Genome> genomes;
	std::vector<Creature> creatures;
	std::vector<gl2d::Vec2> spawnPositions;

	float generationElapsed = 0.0f;
	int generation = 0;

	float bestFitnessEver = 0.0f;
	Genome bestGenomeEver;
	bool hasBestGenomeEver = false;

	std::vector<GenerationStats> history;

	std::mt19937 rng;
};

} /* namespace walkers */

#endif /* POPULATION_HPP_ */
