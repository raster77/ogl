#ifndef GAMEPAD_HPP_
#define GAMEPAD_HPP_

#include <string>

namespace gl2d {

/**
 * @brief Gamepad identifiers and real-time gamepad state queries, in the style of SFML's
 * `sf::Joystick` -- but built on GLFW's standardized gamepad mapping (the SDL `gamecontrollerdb`
 * layout) rather than a device's raw axes/buttons, so `Button::A`/`Axis::LeftX` mean the same
 * physical control on an Xbox, PlayStation or generic controller instead of an ordinal that varies
 * by device and driver.
 *
 * Unlike `Keyboard`/`Mouse`, none of these queries take a `RenderWindow&`: GLFW tracks joystick/
 * gamepad state process-wide rather than per window (there is no windowed overload of
 * `glfwGetGamepadState`), so there is no window handle for these to disambiguate against.
 *
 * A physically connected controller GLFW has no mapping for (`glfwJoystickIsGamepad` false --
 * an unusual or very old device absent from GLFW's bundled mapping database) reads as not
 * connected here; there is no raw-joystick fallback, and no `Event::GamepadConnected` is raised
 * for it either.
 *
 * Taking no `RenderWindow&` does not mean these work without one: GLFW itself must be up, which
 * `RenderWindow` brings up on its first successful `create()` and tears down when the last window
 * is destroyed. Outside that window, every query here returns its neutral value (`false`, `0`, an
 * empty name) rather than reaching a GLFW that would reject it.
 */
class Gamepad {
public:
	/** @brief Largest number of simultaneously connected gamepads GLFW can report
	 * (`GLFW_JOYSTICK_1` .. `GLFW_JOYSTICK_16`). Valid ids are `0` to `COUNT - 1`. */
	static constexpr unsigned int COUNT = 16;

	/**
	 * @brief A standardized gamepad button, independent of the underlying GLFW/device mapping.
	 */
	enum class Button {
		A, B, X, Y,
		LeftBumper, RightBumper,
		Back, Start, Guide,
		LeftThumb, RightThumb,
		DPadUp, DPadRight, DPadDown, DPadLeft,
	};

	/**
	 * @brief A standardized gamepad axis, independent of the underlying GLFW/device mapping.
	 */
	enum class Axis {
		LeftX, LeftY, RightX, RightY, LeftTrigger, RightTrigger,
	};

	/**
	 * @brief Tells whether a gamepad is connected and recognized under GLFW's standardized
	 * mapping.
	 *
	 * @param id Gamepad slot, `0` to `COUNT - 1`.
	 * @return `true` if a mapped gamepad is present at `id`.
	 */
	static bool isConnected(unsigned int id);

	/**
	 * @brief Tells whether a gamepad button is currently held down.
	 *
	 * @param id Gamepad slot, `0` to `COUNT - 1`.
	 * @param button Button to check.
	 * @return `true` if pressed; `false` if released, or if no gamepad is connected at `id`.
	 */
	static bool isButtonPressed(unsigned int id, Button button);

	/**
	 * @brief Gets a gamepad axis' current position.
	 *
	 * @param id Gamepad slot, `0` to `COUNT - 1`.
	 * @param axis Axis to read.
	 * @return The axis position, matching GLFW's own `GLFWgamepadstate::axes` range: `[-1, 1]`
	 * for a stick axis, and `-1` (released) to `1` (fully pulled) for a trigger axis -- not
	 * remapped to `[0, 1]`. `0` if no gamepad is connected at `id`.
	 */
	static float getAxisPosition(unsigned int id, Axis axis);

	/**
	 * @brief Gets a connected gamepad's human-readable name.
	 *
	 * @param id Gamepad slot, `0` to `COUNT - 1`.
	 * @return The name GLFW's mapping database assigns it (`glfwGetGamepadName`), or an empty
	 * string if no gamepad is connected at `id`. Returned by value: GLFW's own string is only valid
	 * until that gamepad is disconnected or the mappings are updated, so it is copied out here
	 * rather than handed to the caller to outlive.
	 */
	static std::string getName(unsigned int id);
};

} /* namespace gl2d */

#endif /* GAMEPAD_HPP_ */
