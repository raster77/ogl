#ifndef KEYBOARD_HPP_
#define KEYBOARD_HPP_

namespace gl2d {

class RenderWindow;

/**
 * @brief Keyboard key identifiers and real-time key state queries, in the style of SFML's
 * `sf::Keyboard`.
 */
class Keyboard {
public:
	/**
	 * @brief A keyboard key, independent of the underlying GLFW key code.
	 */
	enum class Key {
		Unknown = -1,
		A, B, C, D, E, F, G, H, I, J, K, L, M, N, O, P, Q, R, S, T, U, V, W, X, Y, Z,
		Num0, Num1, Num2, Num3, Num4, Num5, Num6, Num7, Num8, Num9,
		Escape,
		LControl, LShift, LAlt, LSystem,
		RControl, RShift, RAlt, RSystem,
		Menu,
		LBracket, RBracket,
		Semicolon, Comma, Period, Quote, Slash, Backslash, Tilde, Equal, Hyphen,
		Space, Enter, Backspace, Tab,
		PageUp, PageDown, End, Home, Insert, Delete,
		Add, Subtract, Multiply, Divide,
		Left, Right, Up, Down,
		Numpad0, Numpad1, Numpad2, Numpad3, Numpad4, Numpad5, Numpad6, Numpad7, Numpad8, Numpad9,
		F1, F2, F3, F4, F5, F6, F7, F8, F9, F10, F11, F12, F13, F14, F15,
		Pause,
	};

	/**
	 * @brief Tells whether a key is currently held down.
	 *
	 * Unlike SFML's OS-wide query, GLFW only tracks key state per window, so this takes one to query
	 * -- see `Mouse::isButtonPressed` for the same reason on the mouse side.
	 *
	 * @param window Window to query key state from.
	 * @param key Key to check.
	 * @return `true` if the key is currently pressed, `false` if released or unrecognized.
	 */
	static bool isKeyPressed(const RenderWindow& window, Key key);
};

} /* namespace gl2d */

#endif /* KEYBOARD_HPP_ */
