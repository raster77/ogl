#ifndef GENETICS_HPP_
#define GENETICS_HPP_

#include "gl2d/Math.hpp"

#include <cstddef>
#include <random>
#include <vector>

namespace walkers {

/**
 * @brief One point mass of a creature's body, positioned relative to its spawn point.
 */
struct NodeGene {
	gl2d::Vec2 position;
};

/**
 * @brief A distance constraint between two nodes whose rest length oscillates sinusoidally over
 * time -- what actually drives a creature's locomotion.
 */
struct MuscleGene {
	std::size_t nodeA;
	std::size_t nodeB;
	float baseLength;
	float amplitude;
	float frequency;
	float phase;
};

/**
 * @brief A creature's whole evolvable body: a set of nodes and the muscles connecting them.
 *
 * Both the node layout and the muscle connectivity are part of the genome, not just muscle
 * behaviour, so two genomes can describe entirely different body shapes -- this is what makes the
 * population's morphology, not just its gait, subject to evolution.
 */
struct Genome {
	std::vector<NodeGene> nodes;
	std::vector<MuscleGene> muscles;
};

/**
 * @brief Builds a random genome: a random node layout connected by a random spanning tree plus a
 * handful of extra muscles, so every generated creature starts out as one connected structure.
 *
 * @param rng Random engine to draw from.
 * @return A new random genome.
 */
Genome randomGenome(std::mt19937& rng);

/**
 * @brief Builds a mutated copy of a genome: small parameter jitter on every node/muscle, plus an
 * occasional structural change (adding/removing a node or a muscle).
 *
 * @param parent Genome to copy and mutate; left unchanged.
 * @param rng Random engine to draw from.
 * @return The mutated copy.
 */
Genome mutate(const Genome& parent, std::mt19937& rng);

/**
 * @brief Builds a child genome by combining two parents' nodes and muscles.
 *
 * Node genes have no stable per-gene identity to align two arbitrary genomes on (no NEAT-style
 * innovation numbers), so this combines them positionally instead: each of the first
 * `min(parentA.nodes.size(), parentB.nodes.size())` node slots is copied from a uniformly random
 * parent, and any node beyond that shared range comes from whichever parent has more of them --
 * mixing existing structure rather than growing a body past what either parent already built. A
 * muscle is kept only if both node indices it references still fall within the child's node count
 * (the same validity test `mutateRemoveNode` applies when a single genome shrinks); an edge present
 * in both parents (same node pair) keeps one copy, picked at random, while an edge unique to one
 * parent is always inherited. Because every one of `parentA`'s own muscles only ever references
 * indices below `parentA.nodes.size()`, which never exceeds the child's node count, the child is
 * always at least as connected as `parentA` was, plus whatever `parentB` contributes on top -- this
 * is deliberately not full NEAT crossover, but it never depends on the two genomes matching, and
 * `mutate` is expected to run on the result afterward to adapt whatever mismatch this positional
 * alignment leaves behind.
 *
 * @param parentA First parent.
 * @param parentB Second parent.
 * @param rng Random engine to draw from.
 * @return The combined child genome, before mutation.
 */
Genome crossover(const Genome& parentA, const Genome& parentB, std::mt19937& rng);

} /* namespace walkers */

#endif /* GENETICS_HPP_ */
