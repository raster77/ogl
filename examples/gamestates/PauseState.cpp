#include "PauseState.hpp"

#include "GameStateManager.hpp"
#include "MenuState.hpp"

#include "gl2d/Event.hpp"
#include "gl2d/RenderWindow.hpp"

PauseState::PauseState(GameStateManager& manager, const std::shared_ptr<gl2d::Font>& font,
		const gl2d::Vec2& windowSize)
		: GameState(manager), windowSize(windowSize), font(font),
		  pausedText(font, "PAUSED", 48.0f),
		  instructionsText(font, "Escape: resume    Backspace: menu", 20.0f) {
	dimOverlay.setSize(windowSize);
	dimOverlay.setColor(gl2d::Color(0, 0, 0, 160));

	pausedText.setColor(gl2d::Color(230, 230, 230));
	gl2d::Vec2 pausedBounds = pausedText.getLocalBounds().getSize();
	pausedText.setPosition(gl2d::Vec2((windowSize.x - pausedBounds.x) / 2.0f, windowSize.y * 0.4f));

	instructionsText.setColor(gl2d::Color(200, 200, 200));
	gl2d::Vec2 instructionsBounds = instructionsText.getLocalBounds().getSize();
	instructionsText.setPosition(gl2d::Vec2(
			(windowSize.x - instructionsBounds.x) / 2.0f, windowSize.y * 0.4f + 70.0f));
}

void PauseState::handleEvent(const gl2d::Event& event) {
	if (const auto* key = event.getIf<gl2d::Event::KeyPressed>()) {
		if (key->code == gl2d::Keyboard::Key::Escape) {
			manager.requestPop();
		} else if (key->code == gl2d::Keyboard::Key::Backspace) {
			manager.requestChange(std::make_unique<MenuState>(manager, font, windowSize));
		}
	}
}

void PauseState::update(float deltaTime) {
	(void) deltaTime;
}

void PauseState::render(gl2d::RenderWindow& window) {
	window.draw(dimOverlay);
	window.draw(pausedText);
	window.draw(instructionsText);
}
