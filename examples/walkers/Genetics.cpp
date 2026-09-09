#include "Genetics.hpp"
#include "Vec2Math.hpp"

#include <algorithm>
#include <cmath>

namespace walkers {

namespace {

constexpr std::size_t MIN_NODES = 2;
constexpr std::size_t MAX_NODES = 50;
constexpr float NODE_SPREAD = 45.0f;

constexpr float AMPLITUDE_MIN = 0.10f;
constexpr float AMPLITUDE_MAX = 0.45f;
constexpr float AMPLITUDE_CLAMP_MAX = 0.6f;
constexpr float FREQUENCY_MIN = 0.6f;
constexpr float FREQUENCY_MAX = 2.2f;
constexpr float FREQUENCY_CLAMP_MIN = 0.1f;
constexpr float FREQUENCY_CLAMP_MAX = 4.0f;

constexpr float NODE_JITTER_PROB = 0.5f;
constexpr float NODE_JITTER_RANGE = 8.0f;
constexpr float MUSCLE_JITTER_PROB = 0.5f;
constexpr float AMPLITUDE_JITTER = 0.08f;
constexpr float FREQUENCY_JITTER = 0.3f;
constexpr float PHASE_JITTER = 0.6f;
constexpr float BASE_LENGTH_JITTER_FRACTION = 0.1f;
constexpr float BASE_LENGTH_MIN = 4.0f;
constexpr float STRUCTURAL_MUTATION_PROB = 0.3f;

/**
 * @brief Picks a random point inside a disk, biased slightly upward so a fresh body tends to have
 * more of its mass above its spawn point than below it.
 */
gl2d::Vec2 randomBodyPoint(std::mt19937& rng, float radius) {
	std::uniform_real_distribution<float> angleDist(0.0f, 2.0f * gl2d::PI);
	std::uniform_real_distribution<float> radiusDist(0.0f, 1.0f);
	float angle = angleDist(rng);
	float r = radius * std::sqrt(radiusDist(rng));
	return gl2d::Vec2(std::cos(angle) * r, std::sin(angle) * r * 0.7f - radius * 0.3f);
}

bool hasMuscle(const Genome& genome, std::size_t a, std::size_t b) {
	for (const MuscleGene& muscle : genome.muscles) {
		if ((muscle.nodeA == a && muscle.nodeB == b) || (muscle.nodeA == b && muscle.nodeB == a)) {
			return true;
		}
	}
	return false;
}

/**
 * @brief Finds the muscle connecting a given (unordered) pair of node indices, for `crossover` to
 * tell whether both parents agree on an edge and, if so, pick one parent's version of it.
 */
const MuscleGene* findMuscle(const Genome& genome, std::size_t a, std::size_t b) {
	for (const MuscleGene& muscle : genome.muscles) {
		if ((muscle.nodeA == a && muscle.nodeB == b) || (muscle.nodeA == b && muscle.nodeB == a)) {
			return &muscle;
		}
	}
	return nullptr;
}

MuscleGene buildMuscle(const Genome& genome, std::size_t a, std::size_t b, std::mt19937& rng) {
	std::uniform_real_distribution<float> amplitudeDist(AMPLITUDE_MIN, AMPLITUDE_MAX);
	std::uniform_real_distribution<float> frequencyDist(FREQUENCY_MIN, FREQUENCY_MAX);
	std::uniform_real_distribution<float> phaseDist(0.0f, 2.0f * gl2d::PI);

	MuscleGene muscle;
	muscle.nodeA = a;
	muscle.nodeB = b;
	muscle.baseLength = walkers::distance(genome.nodes[a].position, genome.nodes[b].position);
	muscle.amplitude = amplitudeDist(rng);
	muscle.frequency = frequencyDist(rng);
	muscle.phase = phaseDist(rng);
	return muscle;
}

void mutateNodePositions(Genome& genome, std::mt19937& rng) {
	std::uniform_real_distribution<float> chanceDist(0.0f, 1.0f);
	std::uniform_real_distribution<float> jitterDist(-NODE_JITTER_RANGE, NODE_JITTER_RANGE);

	for (NodeGene& node : genome.nodes) {
		if (chanceDist(rng) < NODE_JITTER_PROB) {
			node.position = node.position + gl2d::Vec2(jitterDist(rng), jitterDist(rng));
		}
	}
}

void mutateMuscleParams(Genome& genome, std::mt19937& rng) {
	std::uniform_real_distribution<float> chanceDist(0.0f, 1.0f);
	std::uniform_real_distribution<float> amplitudeJitter(-AMPLITUDE_JITTER, AMPLITUDE_JITTER);
	std::uniform_real_distribution<float> frequencyJitter(-FREQUENCY_JITTER, FREQUENCY_JITTER);
	std::uniform_real_distribution<float> phaseJitter(-PHASE_JITTER, PHASE_JITTER);
	std::uniform_real_distribution<float> baseLengthJitter(-BASE_LENGTH_JITTER_FRACTION,
			BASE_LENGTH_JITTER_FRACTION);

	for (MuscleGene& muscle : genome.muscles) {
		if (chanceDist(rng) >= MUSCLE_JITTER_PROB) {
			continue;
		}
		muscle.amplitude = std::clamp(muscle.amplitude + amplitudeJitter(rng), 0.0f, AMPLITUDE_CLAMP_MAX);
		muscle.frequency = std::clamp(muscle.frequency + frequencyJitter(rng), FREQUENCY_CLAMP_MIN,
				FREQUENCY_CLAMP_MAX);
		muscle.phase += phaseJitter(rng);
		muscle.baseLength = std::max(BASE_LENGTH_MIN, muscle.baseLength * (1.0f + baseLengthJitter(rng)));
	}
}

void mutateAddNode(Genome& genome, std::mt19937& rng) {
	if (genome.nodes.size() >= MAX_NODES) {
		return;
	}
	std::uniform_int_distribution<std::size_t> anchorDist(0, genome.nodes.size() - 1);
	std::size_t anchor = anchorDist(rng);

	NodeGene newNode;
	newNode.position = genome.nodes[anchor].position + randomBodyPoint(rng, NODE_SPREAD * 0.5f);
	genome.nodes.push_back(newNode);
	std::size_t newIndex = genome.nodes.size() - 1;

	genome.muscles.push_back(buildMuscle(genome, anchor, newIndex, rng));

	/* A second connection to a different existing node, when there is one, so a fresh node doesn't
	 * always dangle off a single joint. */
	if (newIndex > 1) {
		std::uniform_int_distribution<std::size_t> secondAnchorDist(0, newIndex - 1);
		std::size_t secondAnchor = secondAnchorDist(rng);
		if (secondAnchor != anchor) {
			genome.muscles.push_back(buildMuscle(genome, secondAnchor, newIndex, rng));
		}
	}
}

void mutateRemoveNode(Genome& genome, std::mt19937& rng) {
	if (genome.nodes.size() <= MIN_NODES) {
		return;
	}
	std::uniform_int_distribution<std::size_t> nodeDist(0, genome.nodes.size() - 1);
	std::size_t removed = nodeDist(rng);

	genome.nodes.erase(genome.nodes.begin() + static_cast<std::ptrdiff_t>(removed));

	std::vector<MuscleGene> keptMuscles;
	keptMuscles.reserve(genome.muscles.size());
	for (MuscleGene muscle : genome.muscles) {
		if (muscle.nodeA == removed || muscle.nodeB == removed) {
			continue;
		}
		if (muscle.nodeA > removed) {
			--muscle.nodeA;
		}
		if (muscle.nodeB > removed) {
			--muscle.nodeB;
		}
		keptMuscles.push_back(muscle);
	}
	genome.muscles = std::move(keptMuscles);
}

void mutateAddMuscle(Genome& genome, std::mt19937& rng) {
	if (genome.nodes.size() < 2) {
		return;
	}
	std::uniform_int_distribution<std::size_t> nodeDist(0, genome.nodes.size() - 1);
	constexpr int MAX_ATTEMPTS = 5;
	for (int attempt = 0; attempt < MAX_ATTEMPTS; ++attempt) {
		std::size_t a = nodeDist(rng);
		std::size_t b = nodeDist(rng);
		if (a != b && !hasMuscle(genome, a, b)) {
			genome.muscles.push_back(buildMuscle(genome, a, b, rng));
			return;
		}
	}
}

void mutateRemoveMuscle(Genome& genome, std::mt19937& rng) {
	/* Keeps at least as many muscles as a spanning tree would need. Not a strict connectivity
	 * guarantee (the removed edge might not have been a redundant one), but enough to keep a
	 * mutated body from routinely falling apart into several limp, muscle-less pieces. */
	if (genome.muscles.size() <= genome.nodes.size() - 1) {
		return;
	}
	std::uniform_int_distribution<std::size_t> muscleDist(0, genome.muscles.size() - 1);
	genome.muscles.erase(genome.muscles.begin() + static_cast<std::ptrdiff_t>(muscleDist(rng)));
}

} /* namespace */

Genome randomGenome(std::mt19937& rng) {
	std::uniform_int_distribution<std::size_t> nodeCountDist(MIN_NODES, MAX_NODES);
	std::size_t nodeCount = nodeCountDist(rng);

	Genome genome;
	genome.nodes.resize(nodeCount);
	for (std::size_t i = 0; i < nodeCount; ++i) {
		genome.nodes[i].position = randomBodyPoint(rng, NODE_SPREAD);
	}

	/* Random spanning tree: every node after the first connects to a uniformly random earlier one,
	 * guaranteeing the whole body starts out as one connected structure. */
	for (std::size_t i = 1; i < nodeCount; ++i) {
		std::uniform_int_distribution<std::size_t> earlierNodeDist(0, i - 1);
		std::size_t parent = earlierNodeDist(rng);
		genome.muscles.push_back(buildMuscle(genome, parent, i, rng));
	}

	/* A handful of extra muscles on top of the spanning tree, for richer structures than a bare
	 * tree. */
	if (nodeCount > 1) {
		std::size_t extraEdges = std::max<std::size_t>(1, nodeCount / 2);
		std::uniform_int_distribution<std::size_t> nodeDist(0, nodeCount - 1);
		for (std::size_t i = 0; i < extraEdges; ++i) {
			std::size_t a = nodeDist(rng);
			std::size_t b = nodeDist(rng);
			if (a != b && !hasMuscle(genome, a, b)) {
				genome.muscles.push_back(buildMuscle(genome, a, b, rng));
			}
		}
	}

	return genome;
}

Genome mutate(const Genome& parent, std::mt19937& rng) {
	Genome genome = parent;

	mutateNodePositions(genome, rng);
	mutateMuscleParams(genome, rng);

	std::uniform_real_distribution<float> chanceDist(0.0f, 1.0f);
	if (chanceDist(rng) < STRUCTURAL_MUTATION_PROB) {
		std::uniform_int_distribution<int> kindDist(0, 3);
		switch (kindDist(rng)) {
			case 0:
				mutateAddNode(genome, rng);
				break;
			case 1:
				mutateRemoveNode(genome, rng);
				break;
			case 2:
				mutateAddMuscle(genome, rng);
				break;
			case 3:
				mutateRemoveMuscle(genome, rng);
				break;
		}
	}

	return genome;
}

Genome crossover(const Genome& parentA, const Genome& parentB, std::mt19937& rng) {
	std::uniform_real_distribution<float> chanceDist(0.0f, 1.0f);

	const Genome& larger = parentB.nodes.size() > parentA.nodes.size() ? parentB : parentA;
	const Genome& smaller = &larger == &parentA ? parentB : parentA;
	std::size_t sharedCount = smaller.nodes.size();

	Genome child;
	child.nodes.resize(larger.nodes.size());
	for (std::size_t i = 0; i < sharedCount; ++i) {
		child.nodes[i] = chanceDist(rng) < 0.5f ? parentA.nodes[i] : parentB.nodes[i];
	}
	for (std::size_t i = sharedCount; i < larger.nodes.size(); ++i) {
		child.nodes[i] = larger.nodes[i];
	}

	/* Every one of parentA's own muscles only ever references indices below parentA.nodes.size(),
	 * which never exceeds child.nodes.size() (the larger of the two parents), so this loop alone
	 * already carries parentA's whole connectivity into the child -- either directly, or replaced by
	 * parentB's version of the same edge. The second loop only has to add whatever parentB
	 * contributes that parentA didn't already have. */
	for (const MuscleGene& muscle : parentA.muscles) {
		const MuscleGene* counterpart = findMuscle(parentB, muscle.nodeA, muscle.nodeB);
		child.muscles.push_back(counterpart != nullptr && chanceDist(rng) < 0.5f ? *counterpart : muscle);
	}
	for (const MuscleGene& muscle : parentB.muscles) {
		if (muscle.nodeA >= child.nodes.size() || muscle.nodeB >= child.nodes.size()) {
			continue;
		}
		if (findMuscle(parentA, muscle.nodeA, muscle.nodeB) == nullptr) {
			child.muscles.push_back(muscle);
		}
	}

	return child;
}

} /* namespace walkers */
