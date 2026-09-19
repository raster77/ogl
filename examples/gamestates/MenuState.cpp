#include "MenuState.hpp"

#include "GameStateManager.hpp"
#include "PlayState.hpp"

#include "gl2d/Event.hpp"
#include "gl2d/RenderWindow.hpp"

#include <cmath>
#include <cstdint>

MenuState::MenuState(GameStateManager& manager, const std::shared_ptr<gl2d::Font>& font,
		const gl2d::Vec2& windowSize)
		: GameState(manager), windowSize(windowSize), font(font),
		  titleText(font, "gl2d gamestates", 56.0f), promptText(font, "Press Enter to play", 24.0f) {
	titleText.setColor(gl2d::Color(230, 230, 230));
	gl2d::Vec2 titleBounds = titleText.getLocalBounds().getSize();
	titleText.setPosition(gl2d::Vec2((windowSize.x - titleBounds.x) / 2.0f, windowSize.y * 0.4f));

	promptText.setColor(gl2d::Color(180, 180, 180));
	gl2d::Vec2 promptBounds = promptText.getLocalBounds().getSize();
	promptText.setPosition(
			gl2d::Vec2((windowSize.x - promptBounds.x) / 2.0f, windowSize.y * 0.4f + 80.0f));
}

void MenuState::handleEvent(const gl2d::Event& event) {
	if (const auto* key = event.getIf<gl2d::Event::KeyPressed>()) {
		if (key->code == gl2d::Keyboard::Key::Enter) {
			manager.requestChange(std::make_unique<PlayState>(manager, font, windowSize));
		}
	}
}

void MenuState::update(float deltaTime) {
	blinkTime += deltaTime;
}

void MenuState::render(gl2d::RenderWindow& window) {
	window.draw(titleText);

	/* Blinking prompt: fades the alpha channel with a cosine rather than hard-toggling
	 * visibility, so it reads as a pulse instead of a flicker. */
	float alpha = 0.5f + 0.5f * std::cos(blinkTime * 3.0f);
	gl2d::Color promptColor = promptText.getColor();
	promptText.setColor(gl2d::Color(promptColor.r, promptColor.g, promptColor.b,
			static_cast<uint8_t>(alpha * 255.0f)));
	window.draw(promptText);
}
