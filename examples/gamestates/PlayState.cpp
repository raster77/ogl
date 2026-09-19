#include "PlayState.hpp"

#include "GameStateManager.hpp"
#include "MenuState.hpp"
#include "PauseState.hpp"

#include "gl2d/Event.hpp"
#include "gl2d/RenderWindow.hpp"

#include <string>

namespace {
const float BALL_RADIUS = 24.0f;
const float BALL_SPEED = 220.0f;
} /* namespace */

PlayState::PlayState(GameStateManager& manager, const std::shared_ptr<gl2d::Font>& font,
		const gl2d::Vec2& windowSize)
		: GameState(manager), windowSize(windowSize), ball(BALL_RADIUS),
		  ballVelocity(BALL_SPEED, BALL_SPEED * 0.75f),
		  hudText(font, "Escape: pause    Backspace: menu", 20.0f), elapsedText(font, "", 20.0f) {
	ball.setOrigin(gl2d::Vec2(BALL_RADIUS, BALL_RADIUS));
	ball.setPosition(gl2d::Vec2(windowSize.x / 2.0f, windowSize.y / 2.0f));
	ball.setColor(gl2d::Color(76, 230, 102));

	hudText.setColor(gl2d::Color(180, 180, 180));
	hudText.setPosition(gl2d::Vec2(30.0f, windowSize.y - 40.0f));

	elapsedText.setColor(gl2d::Color(230, 230, 230));
	elapsedText.setPosition(gl2d::Vec2(30.0f, 30.0f));
}

void PlayState::handleEvent(const gl2d::Event& event) {
	if (const auto* key = event.getIf<gl2d::Event::KeyPressed>()) {
		if (key->code == gl2d::Keyboard::Key::Escape) {
			manager.requestPush(
					std::make_unique<PauseState>(manager, elapsedText.getFont(), windowSize));
		} else if (key->code == gl2d::Keyboard::Key::Backspace) {
			manager.requestChange(
					std::make_unique<MenuState>(manager, elapsedText.getFont(), windowSize));
		}
	}
}

void PlayState::update(float deltaTime) {
	elapsedTime += deltaTime;
	elapsedText.setString("Time: " + std::to_string(static_cast<int>(elapsedTime)) + "s");

	gl2d::Vec2 position = ball.getPosition();
	position = position + ballVelocity * deltaTime;

	/* Bounce off each edge independently by flipping that axis' velocity component, clamping the
	 * position back inside so a large deltaTime spike can't tunnel the ball out of bounds. */
	if (position.x - BALL_RADIUS < 0.0f) {
		position.x = BALL_RADIUS;
		ballVelocity.x = -ballVelocity.x;
	} else if (position.x + BALL_RADIUS > windowSize.x) {
		position.x = windowSize.x - BALL_RADIUS;
		ballVelocity.x = -ballVelocity.x;
	}

	if (position.y - BALL_RADIUS < 0.0f) {
		position.y = BALL_RADIUS;
		ballVelocity.y = -ballVelocity.y;
	} else if (position.y + BALL_RADIUS > windowSize.y) {
		position.y = windowSize.y - BALL_RADIUS;
		ballVelocity.y = -ballVelocity.y;
	}

	ball.setPosition(position);
}

void PlayState::render(gl2d::RenderWindow& window) {
	window.draw(ball);
	window.draw(hudText);
	window.draw(elapsedText);
}
