#include "gl2d/Keyboard.hpp"

#include "gl2d/RenderWindow.hpp"
#include "gl2d/Utf8.hpp"

#include <GLFW/glfw3.h>

#include <cctype>
#include <chrono>
#include <unordered_map>

namespace gl2d {

/**
 * @brief Maps a `Keyboard::Scancode` to its GLFW key code.
 *
 * GLFW key codes are themselves physical positions named after the US layout -- GLFW derives them
 * from the platform scancode -- so they map one-to-one onto `Scancode`, never onto the localized
 * `Key` (which goes through `Keyboard::delocalize` first).
 *
 * The single source of truth for this direction of the gl2d/GLFW key mapping; the reverse
 * direction (GLFW code to `Keyboard::Scancode`, used to build `Event::KeyPressed`/`KeyReleased`)
 * lives next to the GLFW callbacks in `RenderWindow.cpp`, the one other place that talks to GLFW
 * key codes.
 *
 * Every other `Keyboard::Scancode` maps to a real GLFW code, so -Wswitch (armed as -Werror=switch) is
 * what forces a key added later to be given its mapping here -- exactly as `toGlfwButton` relies
 * on it for `Mouse::Button`. A `default:` would instead have such a key silently report "not
 * pressed" forever. The unreachable return past the switch is only there to satisfy the
 * compiler's flow analysis.
 *
 * @param scancode Physical key to translate.
 * @return The matching `GLFW_KEY_*` constant, or -1 for `Scancode::Unknown`.
 */
static int toGlfwKey(Keyboard::Scancode scancode) {
	switch (scancode) {
		case Keyboard::Scancode::A: return GLFW_KEY_A;
		case Keyboard::Scancode::B: return GLFW_KEY_B;
		case Keyboard::Scancode::C: return GLFW_KEY_C;
		case Keyboard::Scancode::D: return GLFW_KEY_D;
		case Keyboard::Scancode::E: return GLFW_KEY_E;
		case Keyboard::Scancode::F: return GLFW_KEY_F;
		case Keyboard::Scancode::G: return GLFW_KEY_G;
		case Keyboard::Scancode::H: return GLFW_KEY_H;
		case Keyboard::Scancode::I: return GLFW_KEY_I;
		case Keyboard::Scancode::J: return GLFW_KEY_J;
		case Keyboard::Scancode::K: return GLFW_KEY_K;
		case Keyboard::Scancode::L: return GLFW_KEY_L;
		case Keyboard::Scancode::M: return GLFW_KEY_M;
		case Keyboard::Scancode::N: return GLFW_KEY_N;
		case Keyboard::Scancode::O: return GLFW_KEY_O;
		case Keyboard::Scancode::P: return GLFW_KEY_P;
		case Keyboard::Scancode::Q: return GLFW_KEY_Q;
		case Keyboard::Scancode::R: return GLFW_KEY_R;
		case Keyboard::Scancode::S: return GLFW_KEY_S;
		case Keyboard::Scancode::T: return GLFW_KEY_T;
		case Keyboard::Scancode::U: return GLFW_KEY_U;
		case Keyboard::Scancode::V: return GLFW_KEY_V;
		case Keyboard::Scancode::W: return GLFW_KEY_W;
		case Keyboard::Scancode::X: return GLFW_KEY_X;
		case Keyboard::Scancode::Y: return GLFW_KEY_Y;
		case Keyboard::Scancode::Z: return GLFW_KEY_Z;
		case Keyboard::Scancode::Num0: return GLFW_KEY_0;
		case Keyboard::Scancode::Num1: return GLFW_KEY_1;
		case Keyboard::Scancode::Num2: return GLFW_KEY_2;
		case Keyboard::Scancode::Num3: return GLFW_KEY_3;
		case Keyboard::Scancode::Num4: return GLFW_KEY_4;
		case Keyboard::Scancode::Num5: return GLFW_KEY_5;
		case Keyboard::Scancode::Num6: return GLFW_KEY_6;
		case Keyboard::Scancode::Num7: return GLFW_KEY_7;
		case Keyboard::Scancode::Num8: return GLFW_KEY_8;
		case Keyboard::Scancode::Num9: return GLFW_KEY_9;
		case Keyboard::Scancode::Escape: return GLFW_KEY_ESCAPE;
		case Keyboard::Scancode::LControl: return GLFW_KEY_LEFT_CONTROL;
		case Keyboard::Scancode::LShift: return GLFW_KEY_LEFT_SHIFT;
		case Keyboard::Scancode::LAlt: return GLFW_KEY_LEFT_ALT;
		case Keyboard::Scancode::LSystem: return GLFW_KEY_LEFT_SUPER;
		case Keyboard::Scancode::RControl: return GLFW_KEY_RIGHT_CONTROL;
		case Keyboard::Scancode::RShift: return GLFW_KEY_RIGHT_SHIFT;
		case Keyboard::Scancode::RAlt: return GLFW_KEY_RIGHT_ALT;
		case Keyboard::Scancode::RSystem: return GLFW_KEY_RIGHT_SUPER;
		case Keyboard::Scancode::Menu: return GLFW_KEY_MENU;
		case Keyboard::Scancode::LBracket: return GLFW_KEY_LEFT_BRACKET;
		case Keyboard::Scancode::RBracket: return GLFW_KEY_RIGHT_BRACKET;
		case Keyboard::Scancode::Semicolon: return GLFW_KEY_SEMICOLON;
		case Keyboard::Scancode::Comma: return GLFW_KEY_COMMA;
		case Keyboard::Scancode::Period: return GLFW_KEY_PERIOD;
		case Keyboard::Scancode::Quote: return GLFW_KEY_APOSTROPHE;
		case Keyboard::Scancode::Slash: return GLFW_KEY_SLASH;
		case Keyboard::Scancode::Backslash: return GLFW_KEY_BACKSLASH;
		case Keyboard::Scancode::Tilde: return GLFW_KEY_GRAVE_ACCENT;
		case Keyboard::Scancode::Equal: return GLFW_KEY_EQUAL;
		case Keyboard::Scancode::Hyphen: return GLFW_KEY_MINUS;
		case Keyboard::Scancode::Space: return GLFW_KEY_SPACE;
		case Keyboard::Scancode::Enter: return GLFW_KEY_ENTER;
		case Keyboard::Scancode::Backspace: return GLFW_KEY_BACKSPACE;
		case Keyboard::Scancode::Tab: return GLFW_KEY_TAB;
		case Keyboard::Scancode::PageUp: return GLFW_KEY_PAGE_UP;
		case Keyboard::Scancode::PageDown: return GLFW_KEY_PAGE_DOWN;
		case Keyboard::Scancode::End: return GLFW_KEY_END;
		case Keyboard::Scancode::Home: return GLFW_KEY_HOME;
		case Keyboard::Scancode::Insert: return GLFW_KEY_INSERT;
		case Keyboard::Scancode::Delete: return GLFW_KEY_DELETE;
		case Keyboard::Scancode::Add: return GLFW_KEY_KP_ADD;
		case Keyboard::Scancode::Subtract: return GLFW_KEY_KP_SUBTRACT;
		case Keyboard::Scancode::Multiply: return GLFW_KEY_KP_MULTIPLY;
		case Keyboard::Scancode::Divide: return GLFW_KEY_KP_DIVIDE;
		case Keyboard::Scancode::Left: return GLFW_KEY_LEFT;
		case Keyboard::Scancode::Right: return GLFW_KEY_RIGHT;
		case Keyboard::Scancode::Up: return GLFW_KEY_UP;
		case Keyboard::Scancode::Down: return GLFW_KEY_DOWN;
		case Keyboard::Scancode::Numpad0: return GLFW_KEY_KP_0;
		case Keyboard::Scancode::Numpad1: return GLFW_KEY_KP_1;
		case Keyboard::Scancode::Numpad2: return GLFW_KEY_KP_2;
		case Keyboard::Scancode::Numpad3: return GLFW_KEY_KP_3;
		case Keyboard::Scancode::Numpad4: return GLFW_KEY_KP_4;
		case Keyboard::Scancode::Numpad5: return GLFW_KEY_KP_5;
		case Keyboard::Scancode::Numpad6: return GLFW_KEY_KP_6;
		case Keyboard::Scancode::Numpad7: return GLFW_KEY_KP_7;
		case Keyboard::Scancode::Numpad8: return GLFW_KEY_KP_8;
		case Keyboard::Scancode::Numpad9: return GLFW_KEY_KP_9;
		case Keyboard::Scancode::F1: return GLFW_KEY_F1;
		case Keyboard::Scancode::F2: return GLFW_KEY_F2;
		case Keyboard::Scancode::F3: return GLFW_KEY_F3;
		case Keyboard::Scancode::F4: return GLFW_KEY_F4;
		case Keyboard::Scancode::F5: return GLFW_KEY_F5;
		case Keyboard::Scancode::F6: return GLFW_KEY_F6;
		case Keyboard::Scancode::F7: return GLFW_KEY_F7;
		case Keyboard::Scancode::F8: return GLFW_KEY_F8;
		case Keyboard::Scancode::F9: return GLFW_KEY_F9;
		case Keyboard::Scancode::F10: return GLFW_KEY_F10;
		case Keyboard::Scancode::F11: return GLFW_KEY_F11;
		case Keyboard::Scancode::F12: return GLFW_KEY_F12;
		case Keyboard::Scancode::F13: return GLFW_KEY_F13;
		case Keyboard::Scancode::F14: return GLFW_KEY_F14;
		case Keyboard::Scancode::F15: return GLFW_KEY_F15;
		case Keyboard::Scancode::Pause: return GLFW_KEY_PAUSE;
		case Keyboard::Scancode::Unknown: return -1;
	}
	return -1;
}

/* Key and Scancode list the same enumerators in the same order, so a key that does not depend on
 * the layout converts by value. This only catches the two lists drifting apart in length; keep
 * them identical when adding a key. */
static_assert(static_cast<int>(Keyboard::Key::Pause) == static_cast<int>(Keyboard::Scancode::Pause),
		"Keyboard::Key and Keyboard::Scancode must list the same enumerators in the same order");

static Keyboard::Key sameNamedKey(Keyboard::Scancode scancode) {
	return static_cast<Keyboard::Key>(static_cast<int>(scancode));
}

static Keyboard::Scancode sameNamedScancode(Keyboard::Key key) {
	return static_cast<Keyboard::Scancode>(static_cast<int>(key));
}

/**
 * @brief Tells whether the character a physical key types depends on the keyboard layout.
 *
 * The letters and the punctuation keys. The digit row is deliberately left out: every layout
 * prints its digits on it, Shift or not, so it stays physical (see `Keyboard::Key`). Relies on
 * `LBracket` through `Hyphen` being contiguous in the enumeration.
 *
 * @param scancode Physical key.
 * @return `true` for a letter or punctuation key.
 */
static bool isLayoutDependent(Keyboard::Scancode scancode) {
	return (scancode >= Keyboard::Scancode::A && scancode <= Keyboard::Scancode::Z)
			|| (scancode >= Keyboard::Scancode::LBracket && scancode <= Keyboard::Scancode::Hyphen);
}

static constexpr Keyboard::Scancode LAYOUT_DEPENDENT_SCANCODES[] = {
	Keyboard::Scancode::A, Keyboard::Scancode::B, Keyboard::Scancode::C, Keyboard::Scancode::D,
	Keyboard::Scancode::E, Keyboard::Scancode::F, Keyboard::Scancode::G, Keyboard::Scancode::H,
	Keyboard::Scancode::I, Keyboard::Scancode::J, Keyboard::Scancode::K, Keyboard::Scancode::L,
	Keyboard::Scancode::M, Keyboard::Scancode::N, Keyboard::Scancode::O, Keyboard::Scancode::P,
	Keyboard::Scancode::Q, Keyboard::Scancode::R, Keyboard::Scancode::S, Keyboard::Scancode::T,
	Keyboard::Scancode::U, Keyboard::Scancode::V, Keyboard::Scancode::W, Keyboard::Scancode::X,
	Keyboard::Scancode::Y, Keyboard::Scancode::Z,
	Keyboard::Scancode::LBracket, Keyboard::Scancode::RBracket, Keyboard::Scancode::Semicolon,
	Keyboard::Scancode::Comma, Keyboard::Scancode::Period, Keyboard::Scancode::Quote,
	Keyboard::Scancode::Slash, Keyboard::Scancode::Backslash, Keyboard::Scancode::Tilde,
	Keyboard::Scancode::Equal, Keyboard::Scancode::Hyphen,
};

/**
 * @brief Gets the key a physical key types in the active layout, if `Keyboard::Key` names it.
 *
 * `glfwGetKeyName` returns the unshifted character, in UTF-8. Only a single ASCII character can
 * match a `Key`: a multi-byte one (AZERTY's "ù", "²") or none at all (a dead key, on some
 * platforms) yields `Key::Unknown`, which callers read as "this key types nothing `Key` names".
 *
 * @param scancode A layout-dependent physical key.
 * @return The matching key, or `Key::Unknown`.
 */
static Keyboard::Key typedKey(Keyboard::Scancode scancode) {
	const char* name = glfwGetKeyName(toGlfwKey(scancode), 0);
	if (!name || name[0] == '\0' || name[1] != '\0') {
		return Keyboard::Key::Unknown;
	}

	char character = static_cast<char>(std::tolower(static_cast<unsigned char>(name[0])));
	if (character >= 'a' && character <= 'z') {
		return static_cast<Keyboard::Key>(static_cast<int>(Keyboard::Key::A) + (character - 'a'));
	}

	switch (character) {
		case '[': return Keyboard::Key::LBracket;
		case ']': return Keyboard::Key::RBracket;
		case ';': return Keyboard::Key::Semicolon;
		case ',': return Keyboard::Key::Comma;
		case '.': return Keyboard::Key::Period;
		case '\'': return Keyboard::Key::Quote;
		case '/': return Keyboard::Key::Slash;
		case '\\': return Keyboard::Key::Backslash;
		case '`': return Keyboard::Key::Tilde;
		case '=': return Keyboard::Key::Equal;
		case '-': return Keyboard::Key::Hyphen;
		default: return Keyboard::Key::Unknown;
	}
}

/**
 * @brief Tells whether some layout-dependent key other than `except` types `key`'s character.
 *
 * Decides whether a key typing an unnamed character may fall back to its physical name: only if
 * that name is not already taken, or two physical keys would report the same `Key` -- AZERTY's
 * ")" key, at the US "-" position, must not claim `Key::Hyphen` in a layout where another key
 * types "-".
 *
 * @param key Key whose character is looked for.
 * @param except Physical key left out of the search.
 * @return `true` if another key types it.
 */
static bool isTypedByAnotherKey(Keyboard::Key key, Keyboard::Scancode except) {
	for (Keyboard::Scancode other : LAYOUT_DEPENDENT_SCANCODES) {
		if (other != except && typedKey(other) == key) {
			return true;
		}
	}
	return false;
}

/**
 * @brief `Keyboard::delocalize` behind a short-lived cache, for the per-frame polling path.
 *
 * `delocalize` asks the OS for the name of up to 37 keys on each call (a `ToUnicode` round trip
 * each on Windows), too much for a game testing several keys every frame. The answers are kept for
 * `CACHE_LIFETIME`, so a layout switched mid-run is still followed, within that delay.
 *
 * @param key Key to convert.
 * @return The physical key typing `key` in the active layout.
 */
static Keyboard::Scancode delocalizeCached(Keyboard::Key key) {
	using Clock = std::chrono::steady_clock;
	static constexpr std::chrono::milliseconds CACHE_LIFETIME(250);
	static std::unordered_map<int, Keyboard::Scancode> cache;
	static Clock::time_point filledAt;

	Clock::time_point now = Clock::now();
	if (now - filledAt > CACHE_LIFETIME) {
		cache.clear();
		filledAt = now;
	}

	auto found = cache.find(static_cast<int>(key));
	if (found != cache.end()) {
		return found->second;
	}

	Keyboard::Scancode scancode = Keyboard::delocalize(key);
	cache.emplace(static_cast<int>(key), scancode);
	return scancode;
}

bool Keyboard::isKeyPressed(const RenderWindow& window, Key key) {
	return isKeyPressed(window, delocalizeCached(key));
}

bool Keyboard::isKeyPressed(const RenderWindow& window, Scancode scancode) {
	GLFWwindow* nativeWindow = window.getNativeWindow();
	if (!nativeWindow) {
		return false;
	}

	int glfwKey = toGlfwKey(scancode);
	if (glfwKey < 0) {
		return false;
	}

	return glfwGetKey(nativeWindow, glfwKey) == GLFW_PRESS;
}

Keyboard::Key Keyboard::localize(Scancode scancode) {
	/* glfwGetKeyName needs an initialized GLFW; outside any window's lifetime there is no layout to
	 * ask, and not even the error callback is installed to report the refusal -- the same guard
	 * Gamepad's queries carry. */
	if (!isLayoutDependent(scancode) || !RenderWindow::isGlfwInitialized()) {
		return sameNamedKey(scancode);
	}

	Key typed = typedKey(scancode);
	if (typed != Key::Unknown) {
		return typed;
	}

	/* Types nothing Key names (AZERTY's "^", "$", "ù"...): falls back to its physical name, unless
	 * another key already types that name's character. */
	Key fallback = sameNamedKey(scancode);
	return isTypedByAnotherKey(fallback, scancode) ? Key::Unknown : fallback;
}

Keyboard::Scancode Keyboard::delocalize(Key key) {
	Scancode sameNamed = sameNamedScancode(key);
	if (!isLayoutDependent(sameNamed) || !RenderWindow::isGlfwInitialized()) {
		return sameNamed;
	}

	for (Scancode scancode : LAYOUT_DEPENDENT_SCANCODES) {
		if (typedKey(scancode) == key) {
			return scancode;
		}
	}

	/* No key types it: the inverse of localize's fallback -- the same-named physical key, as long
	 * as that key does not type some other named character itself (localize then reports that
	 * other character for it, and `key` has no position in the active layout). */
	return typedKey(sameNamed) == Key::Unknown ? sameNamed : Scancode::Unknown;
}

/**
 * @brief Gets the fixed English name of a physical key, as labelled on a US keyboard.
 *
 * No `default:`, for the same -Wswitch reason as `toGlfwKey`.
 *
 * @param scancode Physical key.
 * @return The key's US name.
 */
static const char* usName(Keyboard::Scancode scancode) {
	switch (scancode) {
		case Keyboard::Scancode::A: return "A";
		case Keyboard::Scancode::B: return "B";
		case Keyboard::Scancode::C: return "C";
		case Keyboard::Scancode::D: return "D";
		case Keyboard::Scancode::E: return "E";
		case Keyboard::Scancode::F: return "F";
		case Keyboard::Scancode::G: return "G";
		case Keyboard::Scancode::H: return "H";
		case Keyboard::Scancode::I: return "I";
		case Keyboard::Scancode::J: return "J";
		case Keyboard::Scancode::K: return "K";
		case Keyboard::Scancode::L: return "L";
		case Keyboard::Scancode::M: return "M";
		case Keyboard::Scancode::N: return "N";
		case Keyboard::Scancode::O: return "O";
		case Keyboard::Scancode::P: return "P";
		case Keyboard::Scancode::Q: return "Q";
		case Keyboard::Scancode::R: return "R";
		case Keyboard::Scancode::S: return "S";
		case Keyboard::Scancode::T: return "T";
		case Keyboard::Scancode::U: return "U";
		case Keyboard::Scancode::V: return "V";
		case Keyboard::Scancode::W: return "W";
		case Keyboard::Scancode::X: return "X";
		case Keyboard::Scancode::Y: return "Y";
		case Keyboard::Scancode::Z: return "Z";
		case Keyboard::Scancode::Num0: return "0";
		case Keyboard::Scancode::Num1: return "1";
		case Keyboard::Scancode::Num2: return "2";
		case Keyboard::Scancode::Num3: return "3";
		case Keyboard::Scancode::Num4: return "4";
		case Keyboard::Scancode::Num5: return "5";
		case Keyboard::Scancode::Num6: return "6";
		case Keyboard::Scancode::Num7: return "7";
		case Keyboard::Scancode::Num8: return "8";
		case Keyboard::Scancode::Num9: return "9";
		case Keyboard::Scancode::Escape: return "Escape";
		case Keyboard::Scancode::LControl: return "Left Control";
		case Keyboard::Scancode::LShift: return "Left Shift";
		case Keyboard::Scancode::LAlt: return "Left Alt";
		case Keyboard::Scancode::LSystem: return "Left System";
		case Keyboard::Scancode::RControl: return "Right Control";
		case Keyboard::Scancode::RShift: return "Right Shift";
		case Keyboard::Scancode::RAlt: return "Right Alt";
		case Keyboard::Scancode::RSystem: return "Right System";
		case Keyboard::Scancode::Menu: return "Menu";
		case Keyboard::Scancode::LBracket: return "[";
		case Keyboard::Scancode::RBracket: return "]";
		case Keyboard::Scancode::Semicolon: return ";";
		case Keyboard::Scancode::Comma: return ",";
		case Keyboard::Scancode::Period: return ".";
		case Keyboard::Scancode::Quote: return "'";
		case Keyboard::Scancode::Slash: return "/";
		case Keyboard::Scancode::Backslash: return "\\";
		case Keyboard::Scancode::Tilde: return "`";
		case Keyboard::Scancode::Equal: return "=";
		case Keyboard::Scancode::Hyphen: return "-";
		case Keyboard::Scancode::Space: return "Space";
		case Keyboard::Scancode::Enter: return "Enter";
		case Keyboard::Scancode::Backspace: return "Backspace";
		case Keyboard::Scancode::Tab: return "Tab";
		case Keyboard::Scancode::PageUp: return "Page Up";
		case Keyboard::Scancode::PageDown: return "Page Down";
		case Keyboard::Scancode::End: return "End";
		case Keyboard::Scancode::Home: return "Home";
		case Keyboard::Scancode::Insert: return "Insert";
		case Keyboard::Scancode::Delete: return "Delete";
		case Keyboard::Scancode::Add: return "Numpad +";
		case Keyboard::Scancode::Subtract: return "Numpad -";
		case Keyboard::Scancode::Multiply: return "Numpad *";
		case Keyboard::Scancode::Divide: return "Numpad /";
		case Keyboard::Scancode::Left: return "Left";
		case Keyboard::Scancode::Right: return "Right";
		case Keyboard::Scancode::Up: return "Up";
		case Keyboard::Scancode::Down: return "Down";
		case Keyboard::Scancode::Numpad0: return "Numpad 0";
		case Keyboard::Scancode::Numpad1: return "Numpad 1";
		case Keyboard::Scancode::Numpad2: return "Numpad 2";
		case Keyboard::Scancode::Numpad3: return "Numpad 3";
		case Keyboard::Scancode::Numpad4: return "Numpad 4";
		case Keyboard::Scancode::Numpad5: return "Numpad 5";
		case Keyboard::Scancode::Numpad6: return "Numpad 6";
		case Keyboard::Scancode::Numpad7: return "Numpad 7";
		case Keyboard::Scancode::Numpad8: return "Numpad 8";
		case Keyboard::Scancode::Numpad9: return "Numpad 9";
		case Keyboard::Scancode::F1: return "F1";
		case Keyboard::Scancode::F2: return "F2";
		case Keyboard::Scancode::F3: return "F3";
		case Keyboard::Scancode::F4: return "F4";
		case Keyboard::Scancode::F5: return "F5";
		case Keyboard::Scancode::F6: return "F6";
		case Keyboard::Scancode::F7: return "F7";
		case Keyboard::Scancode::F8: return "F8";
		case Keyboard::Scancode::F9: return "F9";
		case Keyboard::Scancode::F10: return "F10";
		case Keyboard::Scancode::F11: return "F11";
		case Keyboard::Scancode::F12: return "F12";
		case Keyboard::Scancode::F13: return "F13";
		case Keyboard::Scancode::F14: return "F14";
		case Keyboard::Scancode::F15: return "F15";
		case Keyboard::Scancode::Pause: return "Pause";
		case Keyboard::Scancode::Unknown: return "Unknown";
	}
	return "Unknown";
}

std::string Keyboard::getDescription(Scancode scancode) {
	/* Only a layout-dependent key is labelled differently from one layout to the next: the digit
	 * row keeps its digit (AZERTY would otherwise read "&" for Num1), and the numpad its "Numpad"
	 * prefix, which glfwGetKeyName would drop. */
	if (isLayoutDependent(scancode) && RenderWindow::isGlfwInitialized()) {
		const char* name = glfwGetKeyName(toGlfwKey(scancode), 0);
		if (name && name[0] != '\0') {
			std::string description(name);
			if (description.size() == 1) {
				description[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(description[0])));
				return description;
			}

			/* A two-byte name holding one Latin-1 letter ("é", "ç", "ù"): its capital sits 0x20 below
			 * (0xDF "ß" and 0xF7 "÷" have none). std::toupper only knows single bytes. */
			std::u32string codepoints = decodeUtf8(description);
			if (codepoints.size() == 1 && codepoints[0] >= 0xE0 && codepoints[0] <= 0xFE
					&& codepoints[0] != 0xF7) {
				char32_t capital = codepoints[0] - 0x20;
				description = std::string{static_cast<char>(0xC0 | (capital >> 6)),
						static_cast<char>(0x80 | (capital & 0x3F))};
			}
			return description;
		}
	}

	return usName(scancode);
}

} /* namespace gl2d */
