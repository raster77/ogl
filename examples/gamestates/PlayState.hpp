#ifndef PLAYSTATE_HPP_
#define PLAYSTATE_HPP_

#include "GameState.hpp"

#include "gl2d/CircleShape.hpp"
#include "gl2d/Font.hpp"
#include "gl2d/Math.hpp"
#include "gl2d/Text.hpp"

#include <memory>

/**
 * @brief The "gameplay" screen: a circle bouncing around the window, plus an elapsed-time
 * counter, to give update()/render() something to show continuity across a pause.
 *
 * Escape pushes a PauseState on top (this state keeps existing underneath, frozen); Backspace
 * changes straight back to a fresh MenuState.
 */
class PlayState : public GameState {
public:
	/**
	 * @brief Builds the gameplay state.
	 * @param manager The owning manager, used to request pausing or returning to the menu.
	 * @param font Font shared with the other states.
	 * @param windowSize Window size, in pixels, used to bounce the circle and lay out the HUD.
	 */
	PlayState(GameStateManager& manager, const std::shared_ptr<gl2d::Font>& font,
			const gl2d::Vec2& windowSize);

	void handleEvent(const gl2d::Event& event) override;
	void update(float deltaTime) override;
	void render(gl2d::RenderWindow& window) override;

private:
	gl2d::Vec2 windowSize;
	gl2d::CircleShape ball;
	gl2d::Vec2 ballVelocity;
	gl2d::Text hudText;
	gl2d::Text elapsedText;
	float elapsedTime = 0.0f;
};

#endif /* PLAYSTATE_HPP_ */
