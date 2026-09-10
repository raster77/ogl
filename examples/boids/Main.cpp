#include "Flock.hpp"
#include "TrailBuffer.hpp"
#include "WorkerPool.hpp"
#include "WorldGrid.hpp"

#include "gl2d/Gl2d.hpp"

#include "imgui.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <memory>
#include <string>

/*
 * Boids demo: a flock of autonomous agents on a toroidal world, each steering by Reynolds' three
 * rules. The point of interest is not the rules -- they are a page of arithmetic -- but what the
 * flock is stored in: a uniform grid rebuilt as a counting sort, structure-of-arrays state kept
 * physically sorted into grid order, and a steering pass split across a persistent thread pool.
 * See Flock.hpp for why each of those is shaped the way it is, and WorkerPool.hpp for the pool.
 *
 * Trails come from a TrailBuffer rather than from remembered positions -- see that header for why
 * an accumulation buffer is the only option that survives the flock being reordered every frame.
 *
 * An ImGui panel edits the flocking rules, the flight model and the agent count live, and reports
 * what each pass costs -- including a switch that runs the frame serially, so the effect of the
 * worker pool can be read straight off the timings rather than taken on trust.
 */

namespace {

/**
 * @brief The number of autonomous agents the flock starts with.
 *
 * Sized against the world area rather than picked outright: this leaves roughly 145 world units
 * between neighbours, which `BoidsConfig::perceptionRadius` actually reaches. Ten times sparser
 * and the boids never see one another -- the flock becomes a scatter of straight lines -- while
 * ten times denser turns every cell of the grid into a crowd. It also puts ~45 boids inside the
 * window-sized patch of world the view starts on.
 */
constexpr std::size_t INITIAL_AGENTS = 8000;

/**
 * @brief Smoothing factor of the exponential moving average the panel's millisecond readouts go
 * through. A raw per-frame duration jitters far too much to read; this settles in about a second
 * while still reacting visibly to a slider being dragged.
 */
constexpr double TIMING_SMOOTHING = 0.03;

/**
 * @brief Folds one sample into an exponential moving average.
 *
 * @param average Running average, updated in place.
 * @param sample Newest measurement.
 */
void accumulate(double& average, double sample) {
	average += (sample - average) * TIMING_SMOOTHING;
}

} /* namespace */

int main() {
	gl2d::WindowProps props("gl2d boids", 1280, 720);
	gl2d::RenderWindow window(props);
	window.setVSync(false);
	window.setFramerateLimit(60);

	/* The view starts showing a window-sized patch of the world, centred on it. `zoomScale` tracks
	 * world units per pixel so a resize can preserve the current zoom while re-matching the
	 * window's aspect ratio. */
	float zoomScale = 1.0f;
	gl2d::View view(gl2d::Vec2(boids::WORLD_SIZE * 0.5f, boids::WORLD_SIZE * 0.5f),
			gl2d::Vec2(static_cast<float>(props.width), static_cast<float>(props.height)));
	window.setView(view);

	/* Started once, before the flock, and outliving it: the threads park between frames rather
	 * than being spawned per dispatch. */
	boids::WorkerPool workers;

	boids::BoidsConfig config;
	boids::Flock flock(INITIAL_AGENTS, config, workers);
	/* Read back rather than kept from above: the flock clamps a few parameters against each other,
	 * and the panel must show what is actually in force. */
	config = flock.getConfig();

	/* Constructed after the window (so its GLFW callbacks chain onto the ones RenderWindow
	 * installed) and declared after it, so destroyed before it while the GL context is alive. */
	gl2d::ImGuiLayer ui(window);

	boids::WorldGrid grid(boids::WORLD_SIZE);
	bool gridEnabled = true;

	boids::TrailBuffer trails(window.getWidth(), window.getHeight());
	bool trailsEnabled = trails.isValid();
	float fadeSeconds = trails.getFadeSeconds();

	bool paused = false;
	bool parallel = flock.isParallel();
	int agentCount = static_cast<int>(flock.size());
	double updateMilliseconds = 0.0;
	double drawMilliseconds = 0.0;

	/* Manual view control: right-drag pans, the wheel zooms about the cursor. */
	bool panning = false;
	gl2d::Vec2 dragStartWorld;

	auto font = std::make_shared<gl2d::Font>("assets/Roboto-Regular.ttf");
	gl2d::Text title(font, "gl2d boids", 40.0f);
	title.setColor(gl2d::Color(230, 230, 230));
	title.setPosition(gl2d::Vec2(24.0f, 20.0f));

	gl2d::Text hints(font, "Right-drag: pan   Wheel: zoom   R: reset   Esc: quit", 22.0f);
	hints.setColor(gl2d::Color(170, 170, 170));
	hints.setPosition(gl2d::Vec2(24.0f, 66.0f));

	gl2d::Clock clock;

	while (!window.shouldClose()) {
		float dt = clock.restart().asSeconds();
		/* Clamp on stalls (tab switch, first frame) so a large dt cannot tunnel a boid through the
		 * flock in one step. */
		dt = std::min(dt, 1.0f / 30.0f);

		while (auto event = window.pollEvent()) {
			if (event->is<gl2d::Event::Closed>()) {
				window.close();
			} else if (const auto* key = event->getIf<gl2d::Event::KeyPressed>()) {
				if (key->code == gl2d::Keyboard::Key::Escape) {
					window.close();
				} else if (key->code == gl2d::Keyboard::Key::R) {
					flock.reset();
				}
			} else if (const auto* pressed = event->getIf<gl2d::Event::MouseButtonPressed>()) {
				/* The camera must not react to a drag or a scroll that belongs to the panel;
				 * wantsMouse is valid from the previous frame's newFrame() on. */
				if (pressed->button == gl2d::Mouse::Button::Right && !ui.wantsMouse()) {
					panning = true;
					dragStartWorld = window.mapPixelToCoords(pressed->position, view);
				}
			} else if (const auto* released = event->getIf<gl2d::Event::MouseButtonReleased>()) {
				if (released->button == gl2d::Mouse::Button::Right) {
					panning = false;
				}
			} else if (const auto* moved = event->getIf<gl2d::Event::MouseMoved>()) {
				if (panning) {
					gl2d::Vec2 world = window.mapPixelToCoords(moved->position, view);
					view.setCenter(view.getCenter() - (world - dragStartWorld));
					dragStartWorld = world;
				}
			} else if (const auto* scrolled = event->getIf<gl2d::Event::MouseWheelScrolled>();
					scrolled != nullptr && !ui.wantsMouse()) {
				/* A positive deltaY scrolls up (toward the viewer), which should zoom in; exp keeps
				 * the zoom multiplicative and symmetric. */
				float factor = std::exp(-scrolled->deltaY * 0.1f);

				/* Clamped here, on the factor itself, rather than on the resulting size: the
				 * centre below is derived from the same factor, so trimming the size afterwards
				 * would zoom by one amount and re-centre for another, sliding the world under the
				 * cursor at both ends of the range. */
				float minimumSize = 40.0f;
				float maximumSize = boids::WORLD_SIZE * 2.0f;
				factor = std::clamp(factor, minimumSize / view.getSize().x,
						maximumSize / view.getSize().x);

				/* Explicitly through `view`, never through the window's own: with trails on, the
				 * scene is rendered into an off-screen target and the window's view is whatever
				 * the HUD last left there. */
				gl2d::Vec2 cursorWorld = window.mapPixelToCoords(scrolled->position, view);

				/* Keep the world point under the cursor fixed while zooming: the centre shifts by
				 * the cursor's offset from the old centre, scaled by how much the zoom changed. */
				gl2d::Vec2 newCenter = view.getCenter()
						+ (cursorWorld - view.getCenter()) * (1.0f - factor);
				view.setSize(gl2d::Vec2(view.getSize().x * factor, view.getSize().y * factor));
				view.setCenter(newCenter);
				zoomScale = view.getSize().x / static_cast<float>(window.getWidth());
			} else if (const auto* resized = event->getIf<gl2d::Event::Resized>()) {
				/* Preserve the current zoom (world units per pixel) and re-match the window's
				 * aspect ratio. */
				view.setSize(gl2d::Vec2(static_cast<float>(resized->width) * zoomScale,
								 static_cast<float>(resized->height) * zoomScale));
				/* The accumulation is in pixels, so it cannot follow a resize; reallocating drops
				 * the trails and they rebuild over the next fade time. */
				trails.resize(resized->width, resized->height);
			}
		}

		/* After the event loop: it is pollEvent that pumps GLFW, and so what feeds ImGui. */
		ui.newFrame();

		/* Parked top-right on first run so it clears the title and the key hints drawn top-left;
		 * FirstUseEver, so a window the user has moved stays where they put it. */
		ImGui::SetNextWindowPos(ImVec2(static_cast<float>(window.getWidth()) - 336.0f, 16.0f),
				ImGuiCond_FirstUseEver);
		ImGui::SetNextWindowSize(ImVec2(320.0f, 0.0f), ImGuiCond_FirstUseEver);
		ImGui::Begin("boids");

		if (ImGui::CollapsingHeader("Flock", ImGuiTreeNodeFlags_DefaultOpen)) {
			ImGui::SliderInt("agents", &agentCount, 100, 30000);
			/* Applied on release rather than per frame: every change re-scatters the flock, which
			 * would be unreadable while a slider is being dragged. */
			if (ImGui::IsItemDeactivatedAfterEdit()) {
				flock.setAgentCount(static_cast<std::size_t>(agentCount));
			}
			ImGui::Checkbox("paused", &paused);
			ImGui::SameLine();
			if (ImGui::Button("re-scatter")) {
				flock.reset();
			}
		}

		bool configChanged = false;
		if (ImGui::CollapsingHeader("Rules", ImGuiTreeNodeFlags_DefaultOpen)) {
			configChanged |= ImGui::SliderFloat("see (r)", &config.perceptionRadius, 20.0f, 400.0f);
			configChanged |= ImGui::SliderFloat("crowd (r)", &config.separationRadius, 5.0f, 200.0f);
			ImGui::TextDisabled("weights");
			configChanged |= ImGui::SliderFloat("separate", &config.separationWeight, 0.0f, 4.0f);
			configChanged |= ImGui::SliderFloat("align", &config.alignmentWeight, 0.0f, 4.0f);
			configChanged |= ImGui::SliderFloat("cohere", &config.cohesionWeight, 0.0f, 4.0f);
		}

		if (ImGui::CollapsingHeader("Flight model", ImGuiTreeNodeFlags_DefaultOpen)) {
			configChanged |= ImGui::SliderFloat("max speed", &config.maxSpeed, 10.0f, 400.0f);
			configChanged |= ImGui::SliderFloat("min speed", &config.minSpeed, 0.0f, 400.0f);
			configChanged |= ImGui::SliderFloat("max force", &config.maxForce, 10.0f, 1200.0f);
			configChanged |= ImGui::SliderFloat("turn rate", &config.maxTurnRate, 10.0f, 1080.0f);
			/* The two figures the turn rate is really about, since neither is obvious from the
			 * slider: how tight a circle a boid can hold, and how long a reversal takes. */
			ImGui::TextDisabled("turn radius %.0f u, half-turn %.2f s",
					static_cast<double>(config.maxSpeed / (config.maxTurnRate * gl2d::PI / 180.0f)),
					static_cast<double>(180.0f / config.maxTurnRate));
		}

		if (ImGui::CollapsingHeader("Appearance", ImGuiTreeNodeFlags_DefaultOpen)) {
			configChanged |= ImGui::SliderFloat("boid size", &config.triangleSize, 2.0f, 60.0f);
			ImGui::Checkbox("grid", &gridEnabled);
			ImGui::BeginDisabled(!trails.isValid());
			if (ImGui::Checkbox("trails", &trailsEnabled) && trailsEnabled) {
				/* Whatever the buffers still hold predates the toggle; compositing it would flash
				 * a frozen frame from whenever trails were last on. */
				trails.clear(window);
			}
			if (ImGui::SliderFloat("fade (s)", &fadeSeconds, 0.05f, 3.0f)) {
				trails.setFadeSeconds(fadeSeconds);
			}
			ImGui::EndDisabled();
		}

		if (configChanged) {
			flock.setConfig(config);
			/* Read back: setConfig clamps, and a slider left showing a value that is not in force
			 * would be a lie the next drag would fight against. */
			config = flock.getConfig();
		}

		if (ImGui::CollapsingHeader("Performance", ImGuiTreeNodeFlags_DefaultOpen)) {
			if (ImGui::Checkbox("parallel", &parallel)) {
				flock.setParallel(parallel);
			}
			ImGui::SameLine();
			ImGui::TextDisabled("%u runners", workers.getRunnerCount());
			ImGui::Text("update %.3f ms", updateMilliseconds);
			ImGui::Text("draw   %.3f ms", drawMilliseconds);
			ImGui::Text("%.1f FPS", static_cast<double>(ImGui::GetIO().Framerate));
			ImGui::TextDisabled("vsync off, frame limiter at 60");
		}

		ImGui::End();

		if (!paused) {
			auto simulationStart = std::chrono::steady_clock::now();
			flock.update(dt);
			auto simulationEnd = std::chrono::steady_clock::now();
			accumulate(updateMilliseconds,
					std::chrono::duration<double, std::milli>(simulationEnd - simulationStart).count());
		}

		auto drawStart = std::chrono::steady_clock::now();
		if (trailsEnabled && trails.isValid()) {
			/* The flock is drawn into the accumulation buffer, over a faded copy of every frame
			 * before it; the window itself only ever receives the composite. beginScene applies
			 * the camera to that target, so no setView is needed here. */
			trails.beginScene(window, view, dt);
			flock.draw(window);
			trails.endScene(window);

			window.clear(gl2d::Color(12, 14, 20));
			/* The grid is drawn on the window, never into the accumulation buffer: it does not
			 * move, so accumulating it would just pile every frame's copy onto the same pixels and
			 * burn it in at full brightness. It goes down before the composite so the trails,
			 * being additive, glow over it. */
			if (gridEnabled) {
				window.setView(view);
				grid.draw(window, view);
			}
			trails.composite(window);
		} else {
			window.clear(gl2d::Color(12, 14, 20));
			/* Re-applied every frame: pan/zoom/resize edit this View in place, and the window only
			 * picks a View up when it is handed one. */
			window.setView(view);
			if (gridEnabled) {
				grid.draw(window, view);
			}
			flock.draw(window);
		}
		auto drawEnd = std::chrono::steady_clock::now();
		accumulate(drawMilliseconds,
				std::chrono::duration<double, std::milli>(drawEnd - drawStart).count());
		/* The HUD is screen-space, so it goes back through the default view -- under the world view
		 * its window-pixel positions would land in a corner of the world instead. */
		window.setView(window.getDefaultView());
		window.draw(title);
		window.draw(hints);
		/* Last, so the panel sits on top of the scene: 2D has no depth test, submission order is
		 * drawing order. */
		ui.render();
		window.display();
	}

	return 0;
}
