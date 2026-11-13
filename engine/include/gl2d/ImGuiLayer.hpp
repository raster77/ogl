#ifndef IMGUILAYER_HPP_
#define IMGUILAYER_HPP_

#include "gl2d/ApiExport.hpp"

namespace gl2d {

class RenderWindow;

/**
 * @brief Dear ImGui layer wired onto a `RenderWindow`.
 *
 * Wraps the lifecycle of ImGui's two backends (GLFW for platform input, OpenGL3 for rendering) and
 * their ordering against the `gl2d` pipeline: nothing else is hidden, the UI itself is written with
 * the normal ImGui API between `newFrame()` and `render()`.
 *
 * This header deliberately includes no ImGui header: a consumer that wants to call
 * `ImGui::Begin(...)` includes `"imgui.h"` itself, and targets that do no UI pay nothing at
 * compile time even though `Gl2d.hpp` pulls this file in.
 *
 * Usage:
 * @code
 *     gl2d::RenderWindow window(props);
 *     gl2d::ImGuiLayer ui(window);
 *
 *     while (!window.shouldClose()) {
 *         while (std::optional<gl2d::Event> event = window.pollEvent()) { ... }
 *         ui.newFrame();
 *         ImGui::ShowDemoWindow();
 *         window.clear();
 *         window.draw(sprite);
 *         ui.render();
 *         window.display();
 *     }
 * @endcode
 *
 * ImGui has a single global context, so only one `ImGuiLayer` can exist at a time; a second
 * construction fails with a message on `std::cerr` and leaves `isValid()` at `false`.
 */
class GL2D_API ImGuiLayer {
public:
	/**
	 * @brief Creates the ImGui context and initializes the backends on the given window.
	 *
	 * Must be constructed *after* the `RenderWindow`: the GLFW callbacks installed here chain onto
	 * the ones `RenderWindow` already installed, and the GL context must already exist.
	 *
	 * @param window Window whose GL context and GLFW callbacks are used. The reference is kept: the
	 *               window must outlive this layer.
	 */
	explicit ImGuiLayer(RenderWindow& window);

	/**
	 * @brief Shuts down the backends and destroys the ImGui context.
	 */
	~ImGuiLayer();

	ImGuiLayer(const ImGuiLayer&) = delete;
	ImGuiLayer& operator=(const ImGuiLayer&) = delete;

	/**
	 * @brief Reports whether both backends were initialized successfully.
	 *
	 * @return `true` if `newFrame`/`render` will do anything.
	 */
	bool isValid() const;

	/**
	 * @brief Opens an ImGui frame.
	 *
	 * Call after draining the frame's `pollEvent()` loop: `pollEvent` is what pumps the GLFW queue,
	 * and so what feeds ImGui's inputs.
	 */
	void newFrame();

	/**
	 * @brief Closes the ImGui frame and draws the UI into the window's framebuffer.
	 *
	 * Call after the scene's last `draw` and before `display()`. Switches the render target to the
	 * window first (`RenderWindow::setRenderTarget()`), which flushes the pending quad batch: without
	 * that, the UI would be drawn underneath the scene, or into a `RenderTexture` left active.
	 */
	void render();

	/**
	 * @brief Reports whether ImGui is consuming the mouse this frame.
	 *
	 * The cursor is over an ImGui window or a widget is being manipulated: the application should
	 * ignore its own mouse events.
	 *
	 * @return `true` if ImGui is capturing the mouse.
	 */
	bool wantsMouse() const;

	/**
	 * @brief Reports whether ImGui is consuming the keyboard this frame.
	 *
	 * @return `true` if ImGui is capturing the keyboard (typing into a text field, for example).
	 */
	bool wantsKeyboard() const;

private:
	RenderWindow* window;
	bool initialized = false;
	bool frameStarted = false;

	static bool instanceExists;
};

} /* namespace gl2d */

#endif /* IMGUILAYER_HPP_ */
