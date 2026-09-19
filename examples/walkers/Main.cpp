#include "Creature.hpp"
#include "Genetics.hpp"
#include "Population.hpp"
#include "Vec2Math.hpp"
#include "gl2d/Gl2d.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <memory>
#include <optional>
#include <string>

namespace {

const char* FONT_PATH = "assets/Roboto-Regular.ttf";
const char* GENOME_SAVE_PATH = "walkers_best_genome.json";

constexpr std::size_t POPULATION_SIZE = 20;
constexpr float START_X = 0.0f;
constexpr float FIRST_LANE_Y = 70.0f;
constexpr float LANE_SPACING = 90.0f;

constexpr float FIXED_DT = 1.0f / 120.0f;
constexpr int MAX_STEPS_PER_FRAME = 240;
constexpr float MIN_SPEED_MULTIPLIER = 0.25f;
constexpr float MAX_SPEED_MULTIPLIER = 10.0f;
constexpr float FAST_FORWARD_MULTIPLIER = 20.0f;
constexpr float SPEED_STEP_FACTOR = 1.25f;

constexpr float NODE_RADIUS = 4.0f;
constexpr float OVERVIEW_VERTICAL_PADDING = 90.0f;
constexpr float FOCUS_VIEW_HEIGHT = 260.0f;
constexpr float CAMERA_SMOOTHING = 0.06f;

const gl2d::Color BEST_MUSCLE_COLOR(255, 200, 60);
const gl2d::Color NORMAL_MUSCLE_COLOR(120, 140, 200, 160);
const gl2d::Color BEST_NODE_COLOR(255, 230, 140);
const gl2d::Color NORMAL_NODE_COLOR(170, 185, 230, 190);
const gl2d::Color GROUND_COLOR(70, 75, 90);
const gl2d::Color BACKGROUND_COLOR(18, 19, 26);
const gl2d::Color HUD_TEXT_COLOR(230, 230, 235);
const gl2d::Color CHART_PANEL_COLOR(30, 32, 42, 200);
const gl2d::Color CHART_BEST_COLOR(255, 200, 60);
const gl2d::Color CHART_AVERAGE_COLOR(110, 200, 220);

/**
 * @brief Converts one creature's genome to a JSON document, for `walkers_best_genome.json`.
 *
 * @param genome Genome to serialize.
 * @return The equivalent JSON document.
 */
nlohmann::json genomeToJson(const walkers::Genome& genome) {
	nlohmann::json json;

	json["nodes"] = nlohmann::json::array();
	for (const walkers::NodeGene& node : genome.nodes) {
		json["nodes"].push_back({ { "x", node.position.x }, { "y", node.position.y } });
	}

	json["muscles"] = nlohmann::json::array();
	for (const walkers::MuscleGene& muscle : genome.muscles) {
		json["muscles"].push_back({
				{ "nodeA", muscle.nodeA },
				{ "nodeB", muscle.nodeB },
				{ "baseLength", muscle.baseLength },
				{ "amplitude", muscle.amplitude },
				{ "frequency", muscle.frequency },
				{ "phase", muscle.phase },
		});
	}

	return json;
}

/**
 * @brief Edge-detects a key going from released to pressed, so a toggle key (pause, reset, ...)
 * reacts once per press rather than once per OS auto-repeat event.
 */
bool pressedEdge(const gl2d::RenderWindow& window, gl2d::Keyboard::Key key, bool& previousState) {
	bool current = gl2d::Keyboard::isKeyPressed(window, key);
	bool edge = current && !previousState;
	previousState = current;
	return edge;
}

} /* namespace */

int main() {
	gl2d::WindowProps windowProps("gl2d walkers - genetic algorithm", 1280, 720);
	gl2d::RenderWindow window(windowProps);
	window.setVSync(true);

	auto font = std::make_shared<gl2d::Font>(FONT_PATH);

	walkers::Population population(POPULATION_SIZE, START_X, FIRST_LANE_Y, LANE_SPACING);

	std::vector<gl2d::RectangleShape> laneGrounds;
	laneGrounds.reserve(POPULATION_SIZE);
	for (std::size_t i = 0; i < POPULATION_SIZE; ++i) {
		gl2d::RectangleShape ground(gl2d::Vec2(400000.0f, 3.0f));
		ground.setPosition(gl2d::Vec2(-2000.0f, FIRST_LANE_Y + static_cast<float>(i) * LANE_SPACING));
		ground.setColor(GROUND_COLOR);
		laneGrounds.push_back(ground);
	}

	gl2d::PrimitiveArray muscleLines(gl2d::PrimitiveType::Lines);
	gl2d::PrimitiveArray nodePolygons(gl2d::PrimitiveType::Triangles);

	gl2d::Text hudText(font, "", 20.0f);
	hudText.setColor(HUD_TEXT_COLOR);
	hudText.setPosition(gl2d::Vec2(20.0f, 16.0f));

	gl2d::Text controlsText(font,
			"Space: pause   +/-: speed   Tab: fast-forward   F: focus best   R: reset   S: save best   Esc: quit",
			16.0f);
	controlsText.setColor(HUD_TEXT_COLOR);

	gl2d::Canvas canvas(window);
	canvas.setFont(font);

	float overviewHeight = static_cast<float>(POPULATION_SIZE - 1) * LANE_SPACING + OVERVIEW_VERTICAL_PADDING * 2.0f;
	float overviewCenterY = FIRST_LANE_Y + static_cast<float>(POPULATION_SIZE - 1) * LANE_SPACING * 0.5f;

	gl2d::View camera;
	float cameraCenterX = START_X;
	float cameraCenterY = overviewCenterY;

	bool paused = false;
	bool fastForward = false;
	bool focusMode = false;
	bool spacePrevious = false;
	bool tabPrevious = false;
	bool fPrevious = false;
	bool rPrevious = false;
	bool sPrevious = false;
	bool speedUpPrevious = false;
	bool speedDownPrevious = false;
	float speedMultiplier = 1.0f;

	float physicsAccumulator = 0.0f;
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

		if (pressedEdge(window, gl2d::Keyboard::Key::Space, spacePrevious)) {
			paused = !paused;
		}
		if (pressedEdge(window, gl2d::Keyboard::Key::Tab, tabPrevious)) {
			fastForward = !fastForward;
		}
		if (pressedEdge(window, gl2d::Keyboard::Key::F, fPrevious)) {
			focusMode = !focusMode;
		}
		if (pressedEdge(window, gl2d::Keyboard::Key::R, rPrevious)) {
			population.reset();
		}
		if (pressedEdge(window, gl2d::Keyboard::Key::S, sPrevious)) {
			std::ofstream out(GENOME_SAVE_PATH);
			out << genomeToJson(population.getBestGenomeSoFar()).dump(2);
		}

		bool speedUpHeld = gl2d::Keyboard::isKeyPressed(window, gl2d::Keyboard::Key::Add)
				|| gl2d::Keyboard::isKeyPressed(window, gl2d::Keyboard::Key::Equal);
		bool speedDownHeld = gl2d::Keyboard::isKeyPressed(window, gl2d::Keyboard::Key::Subtract)
				|| gl2d::Keyboard::isKeyPressed(window, gl2d::Keyboard::Key::Hyphen);
		if (speedUpHeld && !speedUpPrevious) {
			speedMultiplier = std::min(MAX_SPEED_MULTIPLIER, speedMultiplier * SPEED_STEP_FACTOR);
		}
		if (speedDownHeld && !speedDownPrevious) {
			speedMultiplier = std::max(MIN_SPEED_MULTIPLIER, speedMultiplier / SPEED_STEP_FACTOR);
		}
		speedUpPrevious = speedUpHeld;
		speedDownPrevious = speedDownHeld;

		float frameTime = std::min(frameClock.restart().asSeconds(), 0.25f);

		if (!paused) {
			float effectiveMultiplier = fastForward ? FAST_FORWARD_MULTIPLIER : speedMultiplier;
			physicsAccumulator += frameTime * effectiveMultiplier;

			int stepsThisFrame = 0;
			while (physicsAccumulator >= FIXED_DT && stepsThisFrame < MAX_STEPS_PER_FRAME) {
				population.update(FIXED_DT);
				physicsAccumulator -= FIXED_DT;
				stepsThisFrame++;
			}
		}

		std::size_t bestIndex = population.getBestIndex();
		const walkers::Creature& bestCreature = population.getCreature(bestIndex);
		gl2d::Vec2 bestCentroid = bestCreature.centroid();

		float targetCenterY = focusMode ? bestCentroid.y : overviewCenterY;
		cameraCenterX = walkers::lerp(cameraCenterX, bestCentroid.x, CAMERA_SMOOTHING);
		cameraCenterY = walkers::lerp(cameraCenterY, targetCenterY, CAMERA_SMOOTHING);

		float viewHeight = focusMode ? FOCUS_VIEW_HEIGHT : overviewHeight;
		float aspect = static_cast<float>(window.getWidth()) / static_cast<float>(window.getHeight());
		camera.setSize(gl2d::Vec2(viewHeight * aspect, viewHeight));
		camera.setCenter(gl2d::Vec2(cameraCenterX, cameraCenterY));

		std::size_t totalMuscles = 0;
		std::size_t totalNodes = 0;
		for (std::size_t i = 0; i < population.size(); ++i) {
			totalMuscles += population.getCreature(i).getGenome().muscles.size();
			totalNodes += population.getCreature(i).getGenome().nodes.size();
		}

		constexpr int HEX_SIDES = 6;
		muscleLines.resize(totalMuscles * 2);
		nodePolygons.resize(totalNodes * static_cast<std::size_t>(HEX_SIDES) * 3);

		std::size_t muscleVertex = 0;
		std::size_t nodeVertex = 0;
		for (std::size_t i = 0; i < population.size(); ++i) {
			const walkers::Creature& creature = population.getCreature(i);
			const walkers::Genome& genome = creature.getGenome();
			bool isBest = (i == bestIndex);
			const gl2d::Color& muscleColor = isBest ? BEST_MUSCLE_COLOR : NORMAL_MUSCLE_COLOR;
			const gl2d::Color& nodeColor = isBest ? BEST_NODE_COLOR : NORMAL_NODE_COLOR;

			for (const walkers::MuscleGene& muscle : genome.muscles) {
				muscleLines[muscleVertex++] = gl2d::Vertex(creature.getNodePosition(muscle.nodeA), muscleColor);
				muscleLines[muscleVertex++] = gl2d::Vertex(creature.getNodePosition(muscle.nodeB), muscleColor);
			}

			for (std::size_t n = 0; n < genome.nodes.size(); ++n) {
				gl2d::Vec2 center = creature.getNodePosition(n);
				for (int side = 0; side < HEX_SIDES; ++side) {
					float angle0 = static_cast<float>(side) * 2.0f * gl2d::PI / static_cast<float>(HEX_SIDES);
					float angle1 = static_cast<float>(side + 1) * 2.0f * gl2d::PI / static_cast<float>(HEX_SIDES);
					gl2d::Vec2 p0 = center + gl2d::Vec2(std::cos(angle0), std::sin(angle0)) * NODE_RADIUS;
					gl2d::Vec2 p1 = center + gl2d::Vec2(std::cos(angle1), std::sin(angle1)) * NODE_RADIUS;
					nodePolygons[nodeVertex++] = gl2d::Vertex(center, nodeColor);
					nodePolygons[nodeVertex++] = gl2d::Vertex(p0, nodeColor);
					nodePolygons[nodeVertex++] = gl2d::Vertex(p1, nodeColor);
				}
			}
		}

		window.clear(BACKGROUND_COLOR);
		window.setView(camera);

		for (const gl2d::RectangleShape& ground : laneGrounds) {
			window.draw(ground);
		}
		window.draw(muscleLines);
		window.draw(nodePolygons);

		window.setView(window.getDefaultView());

		float liveAverageDistance = 0.0f;
		for (std::size_t i = 0; i < population.size(); ++i) {
			liveAverageDistance += population.getCreature(i).distanceTraveled();
		}
		liveAverageDistance /= static_cast<float>(population.size());

		float generationRemaining = std::max(0.0f,
				population.getGenerationDuration() - population.getGenerationElapsed());

		char hudBuffer[512];
		std::snprintf(hudBuffer, sizeof(hudBuffer),
				"Generation: %d   (next in %.1fs)\n"
				"Best this generation: %.0f px\n"
				"Best ever: %.0f px\n"
				"Average this generation: %.0f px\n"
				"Speed: %.2fx%s%s",
				population.getGeneration(), generationRemaining,
				bestCreature.distanceTraveled(),
				population.getBestFitnessEver(),
				liveAverageDistance,
				speedMultiplier,
				paused ? "   [PAUSED]" : "",
				fastForward ? "   [FAST-FORWARD]" : "");
		hudText.setString(hudBuffer);
		window.draw(hudText);

		controlsText.setPosition(gl2d::Vec2(20.0f,
				static_cast<float>(window.getHeight()) - controlsText.getLocalBounds().height - 16.0f));
		window.draw(controlsText);

		const std::vector<walkers::GenerationStats>& history = population.getHistory();
		if (!history.empty()) {
			float panelWidth = 320.0f;
			float panelHeight = 160.0f;
			float panelX = static_cast<float>(window.getWidth()) - panelWidth - 20.0f;
			float panelY = 20.0f;

			float minValue = 0.0f;
			float maxValue = 1.0f;
			for (const walkers::GenerationStats& stats : history) {
				minValue = std::min(minValue, std::min(stats.bestFitness, stats.averageFitness));
				maxValue = std::max(maxValue, std::max(stats.bestFitness, stats.averageFitness));
			}
			if (maxValue <= minValue) {
				maxValue = minValue + 1.0f;
			}

			canvas.resetTransform();
			canvas.setFillColor(CHART_PANEL_COLOR);
			canvas.fillRect(panelX, panelY, panelWidth, panelHeight);

			canvas.setCharacterSize(14.0f);
			canvas.setFillColor(HUD_TEXT_COLOR);
			canvas.fillText("Fitness by generation", panelX + 10.0f, panelY + 18.0f);
			canvas.setFillColor(CHART_BEST_COLOR);
			canvas.fillText("- best", panelX + 10.0f, panelY + panelHeight - 10.0f);
			canvas.setFillColor(CHART_AVERAGE_COLOR);
			canvas.fillText("- average", panelX + 100.0f, panelY + panelHeight - 10.0f);

			float plotX = panelX + 10.0f;
			float plotY = panelY + 28.0f;
			float plotWidth = panelWidth - 20.0f;
			float plotHeight = panelHeight - 56.0f;

			auto plotPoint = [&](std::size_t index, float value) -> gl2d::Vec2 {
				float t = history.size() > 1
						? static_cast<float>(index) / static_cast<float>(history.size() - 1)
						: 0.0f;
				float normalized = (value - minValue) / (maxValue - minValue);
				return gl2d::Vec2(plotX + t * plotWidth, plotY + (1.0f - normalized) * plotHeight);
			};

			canvas.setLineWidth(2.0f);

			canvas.setStrokeColor(CHART_AVERAGE_COLOR);
			canvas.beginPath();
			for (std::size_t i = 0; i < history.size(); ++i) {
				gl2d::Vec2 p = plotPoint(i, history[i].averageFitness);
				if (i == 0) {
					canvas.moveTo(p.x, p.y);
				} else {
					canvas.lineTo(p.x, p.y);
				}
			}
			canvas.stroke();

			canvas.setStrokeColor(CHART_BEST_COLOR);
			canvas.beginPath();
			for (std::size_t i = 0; i < history.size(); ++i) {
				gl2d::Vec2 p = plotPoint(i, history[i].bestFitness);
				if (i == 0) {
					canvas.moveTo(p.x, p.y);
				} else {
					canvas.lineTo(p.x, p.y);
				}
			}
			canvas.stroke();
		}

		window.display();
	}

	return 0;
}
