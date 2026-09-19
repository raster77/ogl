#ifndef PAUSESTATE_HPP_
#define PAUSESTATE_HPP_

#include "GameState.hpp"

#include "gl2d/Font.hpp"
#include "gl2d/Math.hpp"
#include "gl2d/RectangleShape.hpp"
#include "gl2d/Text.hpp"

#include <memory>

/**
 * @brief Pause overlay pushed on top of PlayState.
 *
 * Reports isTransparent() so the manager keeps rendering the (frozen) PlayState underneath, and
 * leaves isUpdatingBelow() at GameState's default of false so that state stops advancing while
 * this one is on top -- the ball should not keep bouncing while "PAUSED" is on screen. Escape
 * pops back to PlayState; Backspace changes all the way back to a fresh MenuState, tearing this
 * state and PlayState down together.
 */
class PauseState : public GameState {
public:
	/**
	 * @brief Builds the pause overlay.
	 * @param manager The owning manager, used to request resuming or returning to the menu.
	 * @param font Font shared with the other states.
	 * @param windowSize Window size, in pixels, used to size the dim overlay and center the text.
	 */
	PauseState(GameStateManager& manager, const std::shared_ptr<gl2d::Font>& font,
			const gl2d::Vec2& windowSize);

	void handleEvent(const gl2d::Event& event) override;
	void update(float deltaTime) override;
	void render(gl2d::RenderWindow& window) override;

	bool isTransparent() const override {
		return true;
	}

private:
	gl2d::Vec2 windowSize;
	std::shared_ptr<gl2d::Font> font;
	gl2d::RectangleShape dimOverlay;
	gl2d::Text pausedText;
	gl2d::Text instructionsText;
};

#endif /* PAUSESTATE_HPP_ */
