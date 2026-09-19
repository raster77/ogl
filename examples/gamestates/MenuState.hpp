#ifndef MENUSTATE_HPP_
#define MENUSTATE_HPP_

#include "GameState.hpp"

#include "gl2d/Font.hpp"
#include "gl2d/Math.hpp"
#include "gl2d/Text.hpp"

#include <memory>

/**
 * @brief Title screen: shows the game's name and a blinking prompt, and changes to a fresh
 * PlayState when Enter is pressed.
 *
 * Uses GameStateManager::requestChange() rather than requestPush(), since a menu is not a state a
 * player should ever come "back" to via a pop -- once play starts, the menu itself is torn down.
 */
class MenuState : public GameState {
public:
	/**
	 * @brief Builds the menu.
	 * @param manager The owning manager, used to request the switch to PlayState.
	 * @param font Font shared with the other states.
	 * @param windowSize Window size, in pixels, used to center the title and prompt.
	 */
	MenuState(GameStateManager& manager, const std::shared_ptr<gl2d::Font>& font,
			const gl2d::Vec2& windowSize);

	void handleEvent(const gl2d::Event& event) override;
	void update(float deltaTime) override;
	void render(gl2d::RenderWindow& window) override;

private:
	gl2d::Vec2 windowSize;
	std::shared_ptr<gl2d::Font> font;
	gl2d::Text titleText;
	gl2d::Text promptText;
	float blinkTime = 0.0f;
};

#endif /* MENUSTATE_HPP_ */
