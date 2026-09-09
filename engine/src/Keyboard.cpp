#include "gl2d/Keyboard.hpp"

#include "gl2d/RenderWindow.hpp"

#include <GLFW/glfw3.h>

namespace gl2d {

/**
 * @brief Maps a `Keyboard::Key` to its GLFW key code.
 *
 * The single source of truth for this direction of the gl2d/GLFW key mapping; the reverse
 * direction (GLFW code to `Keyboard::Key`, used to build `Event::KeyPressed`/`KeyReleased`) lives
 * next to the GLFW callbacks in `RenderWindow.cpp`, the one other place that talks to GLFW key
 * codes.
 *
 * Every other `Keyboard::Key` maps to a real GLFW code, so -Wswitch (armed as -Werror=switch) is
 * what forces a key added later to be given its mapping here -- exactly as `toGlfwButton` relies
 * on it for `Mouse::Button`. A `default:` would instead have such a key silently report "not
 * pressed" forever. The unreachable return past the switch is only there to satisfy the
 * compiler's flow analysis.
 *
 * @param key Key to translate.
 * @return The matching `GLFW_KEY_*` constant, or -1 for `Key::Unknown`.
 */
static int toGlfwKey(Keyboard::Key key) {
	switch (key) {
		case Keyboard::Key::A: return GLFW_KEY_A;
		case Keyboard::Key::B: return GLFW_KEY_B;
		case Keyboard::Key::C: return GLFW_KEY_C;
		case Keyboard::Key::D: return GLFW_KEY_D;
		case Keyboard::Key::E: return GLFW_KEY_E;
		case Keyboard::Key::F: return GLFW_KEY_F;
		case Keyboard::Key::G: return GLFW_KEY_G;
		case Keyboard::Key::H: return GLFW_KEY_H;
		case Keyboard::Key::I: return GLFW_KEY_I;
		case Keyboard::Key::J: return GLFW_KEY_J;
		case Keyboard::Key::K: return GLFW_KEY_K;
		case Keyboard::Key::L: return GLFW_KEY_L;
		case Keyboard::Key::M: return GLFW_KEY_M;
		case Keyboard::Key::N: return GLFW_KEY_N;
		case Keyboard::Key::O: return GLFW_KEY_O;
		case Keyboard::Key::P: return GLFW_KEY_P;
		case Keyboard::Key::Q: return GLFW_KEY_Q;
		case Keyboard::Key::R: return GLFW_KEY_R;
		case Keyboard::Key::S: return GLFW_KEY_S;
		case Keyboard::Key::T: return GLFW_KEY_T;
		case Keyboard::Key::U: return GLFW_KEY_U;
		case Keyboard::Key::V: return GLFW_KEY_V;
		case Keyboard::Key::W: return GLFW_KEY_W;
		case Keyboard::Key::X: return GLFW_KEY_X;
		case Keyboard::Key::Y: return GLFW_KEY_Y;
		case Keyboard::Key::Z: return GLFW_KEY_Z;
		case Keyboard::Key::Num0: return GLFW_KEY_0;
		case Keyboard::Key::Num1: return GLFW_KEY_1;
		case Keyboard::Key::Num2: return GLFW_KEY_2;
		case Keyboard::Key::Num3: return GLFW_KEY_3;
		case Keyboard::Key::Num4: return GLFW_KEY_4;
		case Keyboard::Key::Num5: return GLFW_KEY_5;
		case Keyboard::Key::Num6: return GLFW_KEY_6;
		case Keyboard::Key::Num7: return GLFW_KEY_7;
		case Keyboard::Key::Num8: return GLFW_KEY_8;
		case Keyboard::Key::Num9: return GLFW_KEY_9;
		case Keyboard::Key::Escape: return GLFW_KEY_ESCAPE;
		case Keyboard::Key::LControl: return GLFW_KEY_LEFT_CONTROL;
		case Keyboard::Key::LShift: return GLFW_KEY_LEFT_SHIFT;
		case Keyboard::Key::LAlt: return GLFW_KEY_LEFT_ALT;
		case Keyboard::Key::LSystem: return GLFW_KEY_LEFT_SUPER;
		case Keyboard::Key::RControl: return GLFW_KEY_RIGHT_CONTROL;
		case Keyboard::Key::RShift: return GLFW_KEY_RIGHT_SHIFT;
		case Keyboard::Key::RAlt: return GLFW_KEY_RIGHT_ALT;
		case Keyboard::Key::RSystem: return GLFW_KEY_RIGHT_SUPER;
		case Keyboard::Key::Menu: return GLFW_KEY_MENU;
		case Keyboard::Key::LBracket: return GLFW_KEY_LEFT_BRACKET;
		case Keyboard::Key::RBracket: return GLFW_KEY_RIGHT_BRACKET;
		case Keyboard::Key::Semicolon: return GLFW_KEY_SEMICOLON;
		case Keyboard::Key::Comma: return GLFW_KEY_COMMA;
		case Keyboard::Key::Period: return GLFW_KEY_PERIOD;
		case Keyboard::Key::Quote: return GLFW_KEY_APOSTROPHE;
		case Keyboard::Key::Slash: return GLFW_KEY_SLASH;
		case Keyboard::Key::Backslash: return GLFW_KEY_BACKSLASH;
		case Keyboard::Key::Tilde: return GLFW_KEY_GRAVE_ACCENT;
		case Keyboard::Key::Equal: return GLFW_KEY_EQUAL;
		case Keyboard::Key::Hyphen: return GLFW_KEY_MINUS;
		case Keyboard::Key::Space: return GLFW_KEY_SPACE;
		case Keyboard::Key::Enter: return GLFW_KEY_ENTER;
		case Keyboard::Key::Backspace: return GLFW_KEY_BACKSPACE;
		case Keyboard::Key::Tab: return GLFW_KEY_TAB;
		case Keyboard::Key::PageUp: return GLFW_KEY_PAGE_UP;
		case Keyboard::Key::PageDown: return GLFW_KEY_PAGE_DOWN;
		case Keyboard::Key::End: return GLFW_KEY_END;
		case Keyboard::Key::Home: return GLFW_KEY_HOME;
		case Keyboard::Key::Insert: return GLFW_KEY_INSERT;
		case Keyboard::Key::Delete: return GLFW_KEY_DELETE;
		case Keyboard::Key::Add: return GLFW_KEY_KP_ADD;
		case Keyboard::Key::Subtract: return GLFW_KEY_KP_SUBTRACT;
		case Keyboard::Key::Multiply: return GLFW_KEY_KP_MULTIPLY;
		case Keyboard::Key::Divide: return GLFW_KEY_KP_DIVIDE;
		case Keyboard::Key::Left: return GLFW_KEY_LEFT;
		case Keyboard::Key::Right: return GLFW_KEY_RIGHT;
		case Keyboard::Key::Up: return GLFW_KEY_UP;
		case Keyboard::Key::Down: return GLFW_KEY_DOWN;
		case Keyboard::Key::Numpad0: return GLFW_KEY_KP_0;
		case Keyboard::Key::Numpad1: return GLFW_KEY_KP_1;
		case Keyboard::Key::Numpad2: return GLFW_KEY_KP_2;
		case Keyboard::Key::Numpad3: return GLFW_KEY_KP_3;
		case Keyboard::Key::Numpad4: return GLFW_KEY_KP_4;
		case Keyboard::Key::Numpad5: return GLFW_KEY_KP_5;
		case Keyboard::Key::Numpad6: return GLFW_KEY_KP_6;
		case Keyboard::Key::Numpad7: return GLFW_KEY_KP_7;
		case Keyboard::Key::Numpad8: return GLFW_KEY_KP_8;
		case Keyboard::Key::Numpad9: return GLFW_KEY_KP_9;
		case Keyboard::Key::F1: return GLFW_KEY_F1;
		case Keyboard::Key::F2: return GLFW_KEY_F2;
		case Keyboard::Key::F3: return GLFW_KEY_F3;
		case Keyboard::Key::F4: return GLFW_KEY_F4;
		case Keyboard::Key::F5: return GLFW_KEY_F5;
		case Keyboard::Key::F6: return GLFW_KEY_F6;
		case Keyboard::Key::F7: return GLFW_KEY_F7;
		case Keyboard::Key::F8: return GLFW_KEY_F8;
		case Keyboard::Key::F9: return GLFW_KEY_F9;
		case Keyboard::Key::F10: return GLFW_KEY_F10;
		case Keyboard::Key::F11: return GLFW_KEY_F11;
		case Keyboard::Key::F12: return GLFW_KEY_F12;
		case Keyboard::Key::F13: return GLFW_KEY_F13;
		case Keyboard::Key::F14: return GLFW_KEY_F14;
		case Keyboard::Key::F15: return GLFW_KEY_F15;
		case Keyboard::Key::Pause: return GLFW_KEY_PAUSE;
		case Keyboard::Key::Unknown: return -1;
	}
	return -1;
}

bool Keyboard::isKeyPressed(const RenderWindow& window, Key key) {
	GLFWwindow* nativeWindow = window.getNativeWindow();
	if (!nativeWindow) {
		return false;
	}

	int glfwKey = toGlfwKey(key);
	if (glfwKey < 0) {
		return false;
	}

	return glfwGetKey(nativeWindow, glfwKey) == GLFW_PRESS;
}

} /* namespace gl2d */
