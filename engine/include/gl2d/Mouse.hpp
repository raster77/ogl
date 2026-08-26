#ifndef MOUSE_HPP_
#define MOUSE_HPP_

#include "gl2d/Math.hpp"

namespace gl2d {

class RenderWindow;

/**
 * @brief Mouse button identifiers and real-time mouse state queries, in the style of SFML's
 * `sf::Mouse`.
 */
class Mouse {
public:
	/**
	 * @brief A mouse button.
	 */
	enum class Button {
		Left, Right, Middle, Extra1, Extra2,
	};

	/**
	 * @brief Tells whether a mouse button is currently held down.
	 *
	 * Unlike SFML's OS-wide query, GLFW only tracks button state per window, so this takes one to
	 * query -- see `Keyboard::isKeyPressed` for the same reason on the keyboard side.
	 *
	 * @param window Window to query button state from.
	 * @param button Button to check.
	 * @return `true` if the button is currently pressed.
	 */
	static bool isButtonPressed(const RenderWindow& window, Button button);

	/**
	 * @brief Gets the current cursor position within a window.
	 *
	 * @param window Window to query the cursor position from.
	 * @return The cursor position, in the same window-coordinate space as GLFW's own
	 * `glfwGetCursorPos` -- see `RenderWindow::mapPixelToCoords` for the content-scale caveat that
	 * applies before feeding this into it.
	 */
	static Vec2 getPosition(const RenderWindow& window);
};

} /* namespace gl2d */

#endif /* MOUSE_HPP_ */
