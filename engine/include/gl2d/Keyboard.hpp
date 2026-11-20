#ifndef KEYBOARD_HPP_
#define KEYBOARD_HPP_

#include "gl2d/ApiExport.hpp"

#include <string>

namespace gl2d {

class RenderWindow;

/**
 * @brief Keyboard key identifiers and real-time key state queries.
 *
 * A key has two identities, and which one is right depends on what it is used for:
 * - **`Scancode`** names a *physical position*, by what is printed there on a US QWERTY keyboard,
 *   whatever layout is active. On an AZERTY keyboard, the key labelled "Z" is `Scancode::W`. That
 *   is what movement bindings want: `W`/`A`/`S`/`D` stays a cross under the left hand on every
 *   layout (ZQSD on AZERTY, with no code change).
 * - **`Key`** names the *character printed on the key* in the active layout. On an AZERTY keyboard,
 *   the key labelled "Z" is `Key::Z`. That is what a shortcut named after a letter wants: "Ctrl+Z
 *   to undo", "press H for help".
 *
 * `localize`/`delocalize` convert between the two, through `glfwGetKeyName` -- they follow a layout
 * change made while the program runs. Only the keys whose character depends on the layout (the
 * letters and the punctuation keys) can differ between the two; every other key -- the digit row
 * included, see `Key` -- has the same value in both.
 *
 * For text input, neither is right: listen to `Event::TextEntered`, which carries the actual
 * character, shift state and dead keys included.
 */
class GL2D_API Keyboard {
public:
	/**
	 * @brief A physical key position, named after the key printed there on a US QWERTY keyboard,
	 * whatever layout is active.
	 *
	 * Lists exactly the same enumerators as `Key`, in the same order: a key that does not depend on
	 * the layout converts between the two by value.
	 */
	enum class Scancode {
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
	 * @brief A key, identified by the character it produces in the active keyboard layout.
	 *
	 * A letter or punctuation key reports the value of the (unshifted) character it types: on
	 * AZERTY, the key at the US "Q" position reports `Key::A`,
	 * and the one at the US ";" position reports `Key::M`.
	 *
	 * Where the active layout gives no key a character this enumeration names, the key keeps its
	 * physical meaning instead of becoming unreachable: AZERTY types no unshifted "[", so `Key::LBracket`
	 * stays the key at the US "[" position. The digit row is always physical, since every layout
	 * prints its digits on it even where they need Shift (AZERTY's unshifted row is `& é " ' ( ...`).
	 * A key whose own character is unnamed here *and* whose physical name is already taken by another
	 * key's character reports `Key::Unknown`; its `Scancode` is still reported alongside it.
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
	 * @brief Tells whether the key producing a given character in the active layout is held down.
	 *
	 * GLFW only tracks key state per window, so this takes one to query -- see
	 * `Mouse::isButtonPressed` for the same reason on the mouse side.
	 *
	 * @param window Window to query key state from.
	 * @param key Key to check; resolved to a physical key through `delocalize`, whose answer is
	 * cached for 250 ms here (a layout switched mid-run is followed within that delay). Not thread-safe.
	 * @return `true` if the key is currently pressed, `false` if released, unrecognized, or absent
	 * from the active layout.
	 */
	static bool isKeyPressed(const RenderWindow& window, Key key);

	/**
	 * @brief Tells whether the key at a given physical position is held down, whatever the layout.
	 *
	 * @param window Window to query key state from.
	 * @param scancode Physical key to check.
	 * @return `true` if the key is currently pressed, `false` if released or unrecognized.
	 */
	static bool isKeyPressed(const RenderWindow& window, Scancode scancode);

	/**
	 * @brief Gets the key a physical position produces in the active layout.
	 *
	 * Without an initialized GLFW (no `RenderWindow` alive), no layout can be queried, and the
	 * same-named key is returned.
	 *
	 * @param scancode Physical key.
	 * @return The matching layout key -- the same-named one for every key that does not depend on
	 * the layout -- or `Key::Unknown` (see `Key`).
	 */
	static Key localize(Scancode scancode);

	/**
	 * @brief Gets the physical position of the key producing a given character in the active layout.
	 *
	 * The inverse of `localize`. Without an initialized GLFW, the same-named scancode is returned.
	 *
	 * @param key Layout key.
	 * @return The physical key `localize` maps to `key`, or `Scancode::Unknown` if the active layout
	 * has none.
	 */
	static Scancode delocalize(Key key);

	/**
	 * @brief Gets a human-readable name for a physical key, as labelled in the active layout.
	 *
	 * Meant for showing a physical binding to the user (a controls screen): `Scancode::W` reads "Z"
	 * on AZERTY. A key that types a character reads as that character (uppercased if it is an ASCII
	 * letter, UTF-8 otherwise); every other key reads as a fixed English name ("Escape", "F1",
	 * "Left Shift").
	 *
	 * @param scancode Physical key.
	 * @return The key's name, UTF-8; `"Unknown"` for `Scancode::Unknown`.
	 */
	static std::string getDescription(Scancode scancode);
};

} /* namespace gl2d */

#endif /* KEYBOARD_HPP_ */
