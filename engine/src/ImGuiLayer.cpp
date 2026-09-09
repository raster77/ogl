#include "gl2d/ImGuiLayer.hpp"

#include "gl2d/RenderWindow.hpp"

#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"

#include <iostream>

namespace gl2d {

bool ImGuiLayer::instanceExists = false;

ImGuiLayer::ImGuiLayer(RenderWindow& renderWindow) : window(&renderWindow) {
	if (instanceExists) {
		std::cerr << "[gl2d] an ImGuiLayer already exists; ImGui has a single global context"
				<< std::endl;
		return;
	}

	/* RenderWindow::isValid() is private; getNativeWindow() returns nullptr in exactly the same
	 * cases (failed construction, closed window), and is the public access point provided for it. */
	GLFWwindow* nativeWindow = renderWindow.getNativeWindow();
	if (!nativeWindow) {
		std::cerr << "[gl2d] cannot initialize ImGui on an invalid window" << std::endl;
		return;
	}

	/* ImGui_ImplOpenGL3_Init queries the GL version, and ImGui_ImplOpenGL3_NewFrame creates the
	 * backend's shader/VAO/font atlas: all of it must land in *this* window's context. Contexts are
	 * not shared between RenderWindows, and the one left current is simply the last created or
	 * drawn into -- not necessarily this one. Same reason newFrame() and ~ImGuiLayer do it too. */
	renderWindow.makeContextCurrent();

	IMGUI_CHECKVERSION();
	ImGui::CreateContext();
	ImGui::StyleColorsDark();

	/* install_callbacks = true: the GLFW backend remembers the callbacks already in place and
	 * chain-calls them (see imgui_impl_glfw.h:46). RenderWindow::create installs nine
	 * (framebufferSize, windowClose, windowFocus, key, char, mouseButton, cursorPos, scroll,
	 * cursorEnter) which therefore keep filling the Event queue -- exactly why this layer must be
	 * constructed AFTER the window. */
	if (!ImGui_ImplGlfw_InitForOpenGL(nativeWindow, true)) {
		std::cerr << "[gl2d] ImGui_ImplGlfw_InitForOpenGL failed" << std::endl;
		ImGui::DestroyContext();
		return;
	}

	/* The default (nullptr -> "#version 130") is rejected by some drivers in a core
	 * forward-compatible context, the one RenderWindow always requests. */
	if (!ImGui_ImplOpenGL3_Init("#version 330 core")) {
		std::cerr << "[gl2d] ImGui_ImplOpenGL3_Init failed" << std::endl;
		ImGui_ImplGlfw_Shutdown();
		ImGui::DestroyContext();
		return;
	}

	initialized = true;
	instanceExists = true;
}

ImGuiLayer::~ImGuiLayer() {
	if (!initialized) {
		return;
	}

	/* ImGui_ImplOpenGL3_Shutdown deletes the GL objects the backend created, so it needs the same
	 * context they were created in (see the constructor). */
	window->makeContextCurrent();

	/* A frame left open and never rendered would fail the next NewFrame's assertion; it is closed
	 * here without drawing it, since the window may already be tearing down. */
	if (frameStarted) {
		ImGui::EndFrame();
	}

	ImGui_ImplOpenGL3_Shutdown();
	ImGui_ImplGlfw_Shutdown();
	ImGui::DestroyContext();

	initialized = false;
	instanceExists = false;
}

void ImGuiLayer::newFrame() {
	if (!initialized) {
		return;
	}

	/* The first ImGui_ImplOpenGL3_NewFrame is what actually creates the backend's device objects
	 * (see the constructor); render() gets the context for free through setRenderTarget(). */
	window->makeContextCurrent();

	ImGui_ImplOpenGL3_NewFrame();
	ImGui_ImplGlfw_NewFrame();
	ImGui::NewFrame();
	frameStarted = true;
}

void ImGuiLayer::render() {
	if (!initialized || !frameStarted) {
		return;
	}

	ImGui::Render();
	frameStarted = false;

	/* Two effects, both required (see ImGuiLayer.hpp): setRenderTarget flushes the pending quad
	 * batch -- otherwise the scene would be drawn AFTER the UI -- and switches back to framebuffer
	 * 0, in case a RenderTexture was left active. */
	window->setRenderTarget();

	ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
}

bool ImGuiLayer::isValid() const {
	return initialized;
}

bool ImGuiLayer::wantsMouse() const {
	return initialized && ImGui::GetIO().WantCaptureMouse;
}

bool ImGuiLayer::wantsKeyboard() const {
	return initialized && ImGui::GetIO().WantCaptureKeyboard;
}

} /* namespace gl2d */
