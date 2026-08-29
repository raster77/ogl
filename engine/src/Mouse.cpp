#include "gl2d/Mouse.hpp"

#include "gl2d/RenderWindow.hpp"

#include <GLFW/glfw3.h>

namespace gl2d {

/**
 * @brief Maps a `Mouse::Button` to its GLFW button code.
 *
 * The single source of truth for this direction of the gl2d/GLFW button mapping; the reverse
 * direction lives next to the GLFW callbacks in `RenderWindow.cpp`.
 *
 * No `default:` label, on purpose: every `Mouse::Button` maps to a real GLFW code, so -Wswitch
 * (armed as -Werror=switch) is what forces a button added later to be given its mapping here --
 * exactly as `shaderDataTypeInfo`, `toGlBlendFactor` and `toGlPrimitiveType` rely on it. A
 * `default:` would instead have such a button silently report the *left* button's state. The
 * unreachable return past the switch is only there to satisfy the compiler's flow analysis.
 *
 * @param button Button to translate.
 * @return The matching `GLFW_MOUSE_BUTTON_*` constant, or -1 if the button has no mapping.
 */
static int toGlfwButton(Mouse::Button button) {
	switch (button) {
		case Mouse::Button::Left: return GLFW_MOUSE_BUTTON_LEFT;
		case Mouse::Button::Right: return GLFW_MOUSE_BUTTON_RIGHT;
		case Mouse::Button::Middle: return GLFW_MOUSE_BUTTON_MIDDLE;
		case Mouse::Button::Extra1: return GLFW_MOUSE_BUTTON_4;
		case Mouse::Button::Extra2: return GLFW_MOUSE_BUTTON_5;
	}

	return -1;
}

/**
 * @brief Reads the cursor position and converts it from window to framebuffer pixels.
 *
 * `glfwGetCursorPos` reports window coordinates, while `RenderWindow::getWidth`/`getHeight` (and so
 * `mapPixelToCoords`/`mapCoordsToPixel`) work in framebuffer pixels: the two differ wherever the
 * content scale isn't 1 (a HiDPI/Retina display, or `GLFW_SCALE_TO_MONITOR`). Scaling here keeps
 * `Mouse::getPosition` directly usable with those, instead of matching only on an unscaled display.
 *
 * @param nativeWindow Window to read the cursor position from.
 * @return The cursor position, in framebuffer pixels.
 */
static Vec2 cursorPositionInFramebufferPixels(GLFWwindow* nativeWindow) {
	double x = 0.0;
	double y = 0.0;
	glfwGetCursorPos(nativeWindow, &x, &y);

	int windowWidth = 0;
	int windowHeight = 0;
	glfwGetWindowSize(nativeWindow, &windowWidth, &windowHeight);

	int framebufferWidth = 0;
	int framebufferHeight = 0;
	glfwGetFramebufferSize(nativeWindow, &framebufferWidth, &framebufferHeight);

	double scaleX = (windowWidth > 0) ? static_cast<double>(framebufferWidth) / windowWidth : 1.0;
	double scaleY = (windowHeight > 0) ? static_cast<double>(framebufferHeight) / windowHeight : 1.0;

	return Vec2(static_cast<float>(x * scaleX), static_cast<float>(y * scaleY));
}

bool Mouse::isButtonPressed(const RenderWindow& window, Button button) {
	GLFWwindow* nativeWindow = window.getNativeWindow();
	if (!nativeWindow) {
		return false;
	}

	int glfwButton = toGlfwButton(button);
	if (glfwButton < 0) {
		return false;
	}

	return glfwGetMouseButton(nativeWindow, glfwButton) == GLFW_PRESS;
}

Vec2 Mouse::getPosition(const RenderWindow& window) {
	GLFWwindow* nativeWindow = window.getNativeWindow();
	if (!nativeWindow) {
		return Vec2();
	}

	return cursorPositionInFramebufferPixels(nativeWindow);
}

} /* namespace gl2d */
