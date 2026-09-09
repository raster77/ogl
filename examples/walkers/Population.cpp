#include "Population.hpp"

#include <algorithm>
#include <numeric>

namespace walkers {

namespace {

/* 12s of actual scoring window, plus however long a fresh body takes to settle onto the ground --
 * see Creature::SETTLE_DURATION -- so lengthening or shortening the settle period never changes how
 * long a creature's real gait is judged for. */
constexpr float GENERATION_DURATION = Creature::SETTLE_DURATION + 12.0f;
constexpr std::size_t ELITE_COUNT = 2;
constexpr std::size_t RANDOM_IMMIGRANT_COUNT = 2;
constexpr std::size_t TOURNAMENT_SIZE = 4;
constexpr float CROSSOVER_PROBABILITY = 0.7f;

} /* namespace */

Population::Population(std::size_t populationSize, float startX, float firstLaneY, float laneSpacing) :
		rng(std::random_device{}()) {
	genomes.reserve(populationSize);
	creatures.resize(populationSize);
	spawnPositions.reserve(populationSize);

	for (std::size_t i = 0; i < populationSize; ++i) {
		genomes.push_back(randomGenome(rng));
		spawnPositions.push_back(gl2d::Vec2(startX, firstLaneY + static_cast<float>(i) * laneSpacing));
		creatures[i].reset(genomes[i], spawnPositions[i]);
	}
}

void Population::update(float dt) {
	for (std::size_t i = 0; i < creatures.size(); ++i) {
		creatures[i].step(dt, generationElapsed, spawnPositions[i].y);
	}

	generationElapsed += dt;
	if (generationElapsed >= GENERATION_DURATION) {
		evolve();
	}
}

void Population::reset() {
	for (std::size_t i = 0; i < creatures.size(); ++i) {
		genomes[i] = randomGenome(rng);
		creatures[i].reset(genomes[i], spawnPositions[i]);
	}

	generationElapsed = 0.0f;
	generation = 0;
	bestFitnessEver = 0.0f;
	hasBestGenomeEver = false;
	history.clear();
}

std::size_t Population::size() const {
	return creatures.size();
}

const Creature& Population::getCreature(std::size_t index) const {
	return creatures[index];
}

std::size_t Population::getBestIndex() const {
	std::size_t best = 0;
	float bestDistance = creatures[0].distanceTraveled();
	for (std::size_t i = 1; i < creatures.size(); ++i) {
		float dist = creatures[i].distanceTraveled();
		if (dist > bestDistance) {
			bestDistance = dist;
			best = i;
		}
	}
	return best;
}

int Population::getGeneration() const {
	return generation;
}

float Population::getGenerationElapsed() const {
	return generationElapsed;
}

float Population::getGenerationDuration() const {
	return GENERATION_DURATION;
}

float Population::getBestFitnessEver() const {
	return bestFitnessEver;
}

const Genome& Population::getBestGenomeSoFar() const {
	std::size_t liveBest = getBestIndex();
	if (!hasBestGenomeEver || creatures[liveBest].distanceTraveled() > bestFitnessEver) {
		return genomes[liveBest];
	}
	return bestGenomeEver;
}

const std::vector<GenerationStats>& Population::getHistory() const {
	return history;
}

void Population::evolve() {
	std::size_t populationSize = creatures.size();

	std::vector<float> fitness(populationSize);
	std::vector<std::size_t> rankedIndices(populationSize);
	std::iota(rankedIndices.begin(), rankedIndices.end(), 0);

	for (std::size_t i = 0; i < populationSize; ++i) {
		fitness[i] = creatures[i].distanceTraveled();
	}

	std::sort(rankedIndices.begin(), rankedIndices.end(), [&fitness](std::size_t a, std::size_t b) {
		return fitness[a] > fitness[b];
	});

	float bestFitness = fitness[rankedIndices.front()];
	float averageFitness = std::accumulate(fitness.begin(), fitness.end(), 0.0f)
			/ static_cast<float>(populationSize);
	history.push_back(GenerationStats{ generation, bestFitness, averageFitness });

	if (!hasBestGenomeEver || bestFitness > bestFitnessEver) {
		bestFitnessEver = bestFitness;
		bestGenomeEver = genomes[rankedIndices.front()];
		hasBestGenomeEver = true;
	}

	std::vector<Genome> nextGenomes;
	nextGenomes.reserve(populationSize);

	for (std::size_t i = 0; i < ELITE_COUNT && i < populationSize; ++i) {
		nextGenomes.push_back(genomes[rankedIndices[i]]);
	}

	for (std::size_t i = 0; i < RANDOM_IMMIGRANT_COUNT && nextGenomes.size() < populationSize; ++i) {
		nextGenomes.push_back(randomGenome(rng));
	}

	std::uniform_int_distribution<std::size_t> tournamentDist(0, populationSize - 1);
	auto pickTournamentWinner = [&]() {
		std::size_t bestContender = tournamentDist(rng);
		for (std::size_t i = 1; i < TOURNAMENT_SIZE; ++i) {
			std::size_t contender = tournamentDist(rng);
			if (fitness[contender] > fitness[bestContender]) {
				bestContender = contender;
			}
		}
		return bestContender;
	};

	std::uniform_real_distribution<float> chanceDist(0.0f, 1.0f);
	while (nextGenomes.size() < populationSize) {
		std::size_t parentA = pickTournamentWinner();
		/* A second, independent tournament for the other parent -- may land on parentA again, which
		 * crossover already handles fine (every muscle agrees with itself, so the child comes out
		 * identical to that parent before mutation runs). */
		Genome child = chanceDist(rng) < CROSSOVER_PROBABILITY
				? crossover(genomes[parentA], genomes[pickTournamentWinner()], rng)
				: genomes[parentA];
		nextGenomes.push_back(mutate(child, rng));
	}

	genomes = std::move(nextGenomes);
	for (std::size_t i = 0; i < populationSize; ++i) {
		creatures[i].reset(genomes[i], spawnPositions[i]);
	}

	generation++;
	generationElapsed = 0.0f;
}

} /* namespace walkers */
