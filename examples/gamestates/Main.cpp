#include "GameStateManager.hpp"
#include "MenuState.hpp"

#include "gl2d/Gl2d.hpp"

#include <memory>
#include <optional>

static const char* FLUCTUATION_FONT_PATH = "assets/Fluctuation.otf";

int main() {
	gl2d::WindowProps windowProps("gl2d gamestates", 1280, 720);
	gl2d::RenderWindow window(windowProps);
	window.setVSync(true);

	auto font = std::make_shared<gl2d::Font>(FLUCTUATION_FONT_PATH);
	gl2d::Vec2 windowSize(static_cast<float>(window.getWidth()), static_cast<float>(window.getHeight()));

	GameStateManager stateManager;
	stateManager.requestPush(std::make_unique<MenuState>(stateManager, font, windowSize));

	gl2d::Clock appClock;
	float previousTime = 0.0f;

	while (!window.shouldClose()) {
		while (std::optional<gl2d::Event> event = window.pollEvent()) {
			if (event->is<gl2d::Event::Closed>()) {
				window.close();
			} else {
				stateManager.handleEvent(*event);
			}
		}

		float time = appClock.getElapsedTime().asSeconds();
		float deltaTime = time - previousTime;
		previousTime = time;

		/* The initial requestPush() above is only queued, not applied yet -- like any
		 * push/pop/change requested from inside a state, it takes effect the next time the
		 * manager processes its pending requests, which update() does on the way out. Checking
		 * isEmpty() only after this first update() is what lets that initial push land. */
		stateManager.update(deltaTime);
		if (stateManager.isEmpty()) {
			break;
		}

		window.clear(gl2d::Color(20, 20, 26));
		stateManager.render(window);
		window.display();
	}

	return 0;
}
