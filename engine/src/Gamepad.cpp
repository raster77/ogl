#include "gl2d/Gamepad.hpp"

#include "gl2d/RenderWindow.hpp"

#include <GLFW/glfw3.h>

namespace gl2d {

/* Gamepad.hpp cannot include GLFW to derive COUNT, so pin the two together here, where it can: a
 * COUNT larger than GLFW's slot count would let the range guards below pass ids that
 * glfwJoystickIsGamepad/glfwGetGamepadState reject with GLFW_INVALID_ENUM, once per scanned slot
 * per frame for a caller polling every id. */
static_assert(Gamepad::COUNT == static_cast<unsigned int>(GLFW_JOYSTICK_LAST) + 1u,
		"Gamepad::COUNT must match the vendored GLFW's joystick slot count");

/**
 * @brief Maps a `Gamepad::Button` to its GLFW standardized gamepad button index.
 *
 * No `default:` label, on purpose -- see `toGlfwKey` in `Keyboard.cpp` for why this project
 * relies on -Wswitch (armed as -Werror=switch) instead: a button added to `Gamepad::Button`
 * without an entry here fails the build rather than silently indexing `GLFWgamepadstate::buttons`
 * with the wrong slot.
 *
 * @param button Button to translate.
 * @return The matching `GLFW_GAMEPAD_BUTTON_*` constant.
 */
static int toGlfwButton(Gamepad::Button button) {
	switch (button) {
		case Gamepad::Button::A: return GLFW_GAMEPAD_BUTTON_A;
		case Gamepad::Button::B: return GLFW_GAMEPAD_BUTTON_B;
		case Gamepad::Button::X: return GLFW_GAMEPAD_BUTTON_X;
		case Gamepad::Button::Y: return GLFW_GAMEPAD_BUTTON_Y;
		case Gamepad::Button::LeftBumper: return GLFW_GAMEPAD_BUTTON_LEFT_BUMPER;
		case Gamepad::Button::RightBumper: return GLFW_GAMEPAD_BUTTON_RIGHT_BUMPER;
		case Gamepad::Button::Back: return GLFW_GAMEPAD_BUTTON_BACK;
		case Gamepad::Button::Start: return GLFW_GAMEPAD_BUTTON_START;
		case Gamepad::Button::Guide: return GLFW_GAMEPAD_BUTTON_GUIDE;
		case Gamepad::Button::LeftThumb: return GLFW_GAMEPAD_BUTTON_LEFT_THUMB;
		case Gamepad::Button::RightThumb: return GLFW_GAMEPAD_BUTTON_RIGHT_THUMB;
		case Gamepad::Button::DPadUp: return GLFW_GAMEPAD_BUTTON_DPAD_UP;
		case Gamepad::Button::DPadRight: return GLFW_GAMEPAD_BUTTON_DPAD_RIGHT;
		case Gamepad::Button::DPadDown: return GLFW_GAMEPAD_BUTTON_DPAD_DOWN;
		case Gamepad::Button::DPadLeft: return GLFW_GAMEPAD_BUTTON_DPAD_LEFT;
	}

	return -1;
}

/**
 * @brief Maps a `Gamepad::Axis` to its GLFW standardized gamepad axis index.
 *
 * No `default:` label either, for the same reason as `toGlfwButton` above.
 *
 * @param axis Axis to translate.
 * @return The matching `GLFW_GAMEPAD_AXIS_*` constant.
 */
static int toGlfwAxis(Gamepad::Axis axis) {
	switch (axis) {
		case Gamepad::Axis::LeftX: return GLFW_GAMEPAD_AXIS_LEFT_X;
		case Gamepad::Axis::LeftY: return GLFW_GAMEPAD_AXIS_LEFT_Y;
		case Gamepad::Axis::RightX: return GLFW_GAMEPAD_AXIS_RIGHT_X;
		case Gamepad::Axis::RightY: return GLFW_GAMEPAD_AXIS_RIGHT_Y;
		case Gamepad::Axis::LeftTrigger: return GLFW_GAMEPAD_AXIS_LEFT_TRIGGER;
		case Gamepad::Axis::RightTrigger: return GLFW_GAMEPAD_AXIS_RIGHT_TRIGGER;
	}

	return -1;
}

/**
 * @brief Tells whether an id may be handed to GLFW at all.
 *
 * The init test is what keeps a query made outside any window's lifetime from raising
 * GLFW_NOT_INITIALIZED -- an error that, before the first create(), no error callback is even
 * installed to report, making "no gamepad plugged in" and "no window opened yet" indistinguishable.
 *
 * @param id Gamepad slot to validate.
 * @return `true` if GLFW is up and `id` is in range.
 */
static bool isQueryable(unsigned int id) {
	return RenderWindow::isGlfwInitialized() && id < Gamepad::COUNT;
}

bool Gamepad::isConnected(unsigned int id) {
	if (!isQueryable(id)) {
		return false;
	}

	return glfwJoystickIsGamepad(static_cast<int>(id)) == GLFW_TRUE;
}

bool Gamepad::isButtonPressed(unsigned int id, Button button) {
	/* -Wswitch guards toGlfwButton against a *missing* enumerator, not against a value cast in from
	 * outside the enum (a button index round-tripped through a config file, say), which would reach
	 * state.buttons as -1. Same guard as Keyboard::isKeyPressed's. */
	int glfwButton = toGlfwButton(button);

	GLFWgamepadstate state;
	if (glfwButton < 0 || !isQueryable(id)
			|| glfwGetGamepadState(static_cast<int>(id), &state) != GLFW_TRUE) {
		return false;
	}

	return state.buttons[glfwButton] == GLFW_PRESS;
}

float Gamepad::getAxisPosition(unsigned int id, Axis axis) {
	/* Out-of-enum guard, exactly as in isButtonPressed above. */
	int glfwAxis = toGlfwAxis(axis);

	GLFWgamepadstate state;
	if (glfwAxis < 0 || !isQueryable(id)
			|| glfwGetGamepadState(static_cast<int>(id), &state) != GLFW_TRUE) {
		return 0.0f;
	}

	return state.axes[glfwAxis];
}

std::string Gamepad::getName(unsigned int id) {
	if (!isQueryable(id) || glfwJoystickIsGamepad(static_cast<int>(id)) != GLFW_TRUE) {
		return "";
	}

	const char* name = glfwGetGamepadName(static_cast<int>(id));
	return name ? name : "";
}

} /* namespace gl2d */
