#include "gl2d/RenderWindow.hpp"

#include <glad/gl.h>
#include <GLFW/glfw3.h>

#include "PreciseSleep.hpp"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstring>
#include <iostream>
#include <limits>

namespace gl2d {

int RenderWindow::windowCount = 0;
bool RenderWindow::glfwInitialized = false;
const RenderWindow* RenderWindow::currentContextWindow = nullptr;
std::vector<RenderWindow*> RenderWindow::liveWindows;
uint64_t RenderWindow::nextContextId = 1;

WindowProps::WindowProps(const std::string& title, int width, int height, uint32_t maxQuads,
		bool fullscreen) :
		title(title), width(width), height(height), maxQuads(maxQuads), fullscreen(fullscreen) {
}

/**
 * @brief Copies a color into a vertex's four normalized bytes.
 *
 * @param destination Vertex color field to fill.
 * @param color Color to store.
 */
static void writeVertexColor(uint8_t (&destination)[4], const Color& color) {
	destination[0] = color.r;
	destination[1] = color.g;
	destination[2] = color.b;
	destination[3] = color.a;
}

/* Built once: the literal is 16 characters, past the small-string buffer, so passing it straight to
 * setMat4(const std::string&) allocated on the heap at every flush and every immediate draw. */
static const std::string VIEW_PROJECTION_UNIFORM = "u_ViewProjection";

View RenderWindow::viewForSize(int width, int height) {
	Vec2 size(static_cast<float>(width), static_cast<float>(height));
	return View(size * 0.5f, size);
}

/**
 * @brief Resolves a view's normalized viewport into pixel coordinates of a target of the given
 * size, in the same top-left-origin, Y-down convention as `mapPixelToCoords`/`mapCoordsToPixel`.
 *
 * @param view View whose viewport to resolve.
 * @param width Target width, in pixels/texels.
 * @param height Target height, in pixels/texels.
 * @param outPosition Set to the viewport's top-left corner, in pixels.
 * @param outSize Set to the viewport's width and height, in pixels.
 */
static void resolveViewportPixels(const View& view, int width, int height, Vec2& outPosition,
		Vec2& outSize) {
	outPosition = Vec2(view.getViewportPosition().x * static_cast<float>(width),
			view.getViewportPosition().y * static_cast<float>(height));
	outSize = Vec2(view.getViewportSize().x * static_cast<float>(width),
			view.getViewportSize().y * static_cast<float>(height));
}

/**
 * @brief Converts a window-coordinate position (as GLFW callbacks report) to framebuffer pixels.
 *
 * `getWidth`/`getHeight` -- and so `mapPixelToCoords`/`mapCoordsToPixel` -- work in framebuffer
 * pixels, while GLFW's mouse callbacks report window coordinates; the two differ wherever the
 * content scale isn't 1 (a HiDPI/Retina display, or `GLFW_SCALE_TO_MONITOR`). Converting here keeps
 * every `Event` mouse position directly usable with those, the same way `Mouse::getPosition` does.
 *
 * @param nativeWindow Window the position was reported for.
 * @param windowX Window-coordinate X position.
 * @param windowY Window-coordinate Y position.
 * @return The matching position, in framebuffer pixels.
 */
static Vec2 windowToFramebufferPosition(GLFWwindow* nativeWindow, double windowX, double windowY) {
	int windowWidth = 0;
	int windowHeight = 0;
	glfwGetWindowSize(nativeWindow, &windowWidth, &windowHeight);

	int framebufferWidth = 0;
	int framebufferHeight = 0;
	glfwGetFramebufferSize(nativeWindow, &framebufferWidth, &framebufferHeight);

	double scaleX = (windowWidth > 0) ? static_cast<double>(framebufferWidth) / windowWidth : 1.0;
	double scaleY = (windowHeight > 0) ? static_cast<double>(framebufferHeight) / windowHeight : 1.0;

	return Vec2(static_cast<float>(windowX * scaleX), static_cast<float>(windowY * scaleY));
}

/**
 * @brief Maps a GLFW key code to a `Keyboard::Scancode` -- both name a physical position.
 *
 * The reverse of `toGlfwKey` in `Keyboard.cpp` -- see that function's comment for why the mapping
 * is kept as two independent switches rather than one shared table.
 *
 * @param glfwKey GLFW key code, as received by `keyCallback`.
 * @return The matching physical key, or `Keyboard::Scancode::Unknown` if there is none.
 */
static Keyboard::Scancode scancodeFromGlfw(int glfwKey) {
	switch (glfwKey) {
		case GLFW_KEY_A: return Keyboard::Scancode::A;
		case GLFW_KEY_B: return Keyboard::Scancode::B;
		case GLFW_KEY_C: return Keyboard::Scancode::C;
		case GLFW_KEY_D: return Keyboard::Scancode::D;
		case GLFW_KEY_E: return Keyboard::Scancode::E;
		case GLFW_KEY_F: return Keyboard::Scancode::F;
		case GLFW_KEY_G: return Keyboard::Scancode::G;
		case GLFW_KEY_H: return Keyboard::Scancode::H;
		case GLFW_KEY_I: return Keyboard::Scancode::I;
		case GLFW_KEY_J: return Keyboard::Scancode::J;
		case GLFW_KEY_K: return Keyboard::Scancode::K;
		case GLFW_KEY_L: return Keyboard::Scancode::L;
		case GLFW_KEY_M: return Keyboard::Scancode::M;
		case GLFW_KEY_N: return Keyboard::Scancode::N;
		case GLFW_KEY_O: return Keyboard::Scancode::O;
		case GLFW_KEY_P: return Keyboard::Scancode::P;
		case GLFW_KEY_Q: return Keyboard::Scancode::Q;
		case GLFW_KEY_R: return Keyboard::Scancode::R;
		case GLFW_KEY_S: return Keyboard::Scancode::S;
		case GLFW_KEY_T: return Keyboard::Scancode::T;
		case GLFW_KEY_U: return Keyboard::Scancode::U;
		case GLFW_KEY_V: return Keyboard::Scancode::V;
		case GLFW_KEY_W: return Keyboard::Scancode::W;
		case GLFW_KEY_X: return Keyboard::Scancode::X;
		case GLFW_KEY_Y: return Keyboard::Scancode::Y;
		case GLFW_KEY_Z: return Keyboard::Scancode::Z;
		case GLFW_KEY_0: return Keyboard::Scancode::Num0;
		case GLFW_KEY_1: return Keyboard::Scancode::Num1;
		case GLFW_KEY_2: return Keyboard::Scancode::Num2;
		case GLFW_KEY_3: return Keyboard::Scancode::Num3;
		case GLFW_KEY_4: return Keyboard::Scancode::Num4;
		case GLFW_KEY_5: return Keyboard::Scancode::Num5;
		case GLFW_KEY_6: return Keyboard::Scancode::Num6;
		case GLFW_KEY_7: return Keyboard::Scancode::Num7;
		case GLFW_KEY_8: return Keyboard::Scancode::Num8;
		case GLFW_KEY_9: return Keyboard::Scancode::Num9;
		case GLFW_KEY_ESCAPE: return Keyboard::Scancode::Escape;
		case GLFW_KEY_LEFT_CONTROL: return Keyboard::Scancode::LControl;
		case GLFW_KEY_LEFT_SHIFT: return Keyboard::Scancode::LShift;
		case GLFW_KEY_LEFT_ALT: return Keyboard::Scancode::LAlt;
		case GLFW_KEY_LEFT_SUPER: return Keyboard::Scancode::LSystem;
		case GLFW_KEY_RIGHT_CONTROL: return Keyboard::Scancode::RControl;
		case GLFW_KEY_RIGHT_SHIFT: return Keyboard::Scancode::RShift;
		case GLFW_KEY_RIGHT_ALT: return Keyboard::Scancode::RAlt;
		case GLFW_KEY_RIGHT_SUPER: return Keyboard::Scancode::RSystem;
		case GLFW_KEY_MENU: return Keyboard::Scancode::Menu;
		case GLFW_KEY_LEFT_BRACKET: return Keyboard::Scancode::LBracket;
		case GLFW_KEY_RIGHT_BRACKET: return Keyboard::Scancode::RBracket;
		case GLFW_KEY_SEMICOLON: return Keyboard::Scancode::Semicolon;
		case GLFW_KEY_COMMA: return Keyboard::Scancode::Comma;
		case GLFW_KEY_PERIOD: return Keyboard::Scancode::Period;
		case GLFW_KEY_APOSTROPHE: return Keyboard::Scancode::Quote;
		case GLFW_KEY_SLASH: return Keyboard::Scancode::Slash;
		case GLFW_KEY_BACKSLASH: return Keyboard::Scancode::Backslash;
		case GLFW_KEY_GRAVE_ACCENT: return Keyboard::Scancode::Tilde;
		case GLFW_KEY_EQUAL: return Keyboard::Scancode::Equal;
		case GLFW_KEY_MINUS: return Keyboard::Scancode::Hyphen;
		case GLFW_KEY_SPACE: return Keyboard::Scancode::Space;
		case GLFW_KEY_ENTER: return Keyboard::Scancode::Enter;
		case GLFW_KEY_BACKSPACE: return Keyboard::Scancode::Backspace;
		case GLFW_KEY_TAB: return Keyboard::Scancode::Tab;
		case GLFW_KEY_PAGE_UP: return Keyboard::Scancode::PageUp;
		case GLFW_KEY_PAGE_DOWN: return Keyboard::Scancode::PageDown;
		case GLFW_KEY_END: return Keyboard::Scancode::End;
		case GLFW_KEY_HOME: return Keyboard::Scancode::Home;
		case GLFW_KEY_INSERT: return Keyboard::Scancode::Insert;
		case GLFW_KEY_DELETE: return Keyboard::Scancode::Delete;
		case GLFW_KEY_KP_ADD: return Keyboard::Scancode::Add;
		case GLFW_KEY_KP_SUBTRACT: return Keyboard::Scancode::Subtract;
		case GLFW_KEY_KP_MULTIPLY: return Keyboard::Scancode::Multiply;
		case GLFW_KEY_KP_DIVIDE: return Keyboard::Scancode::Divide;
		case GLFW_KEY_LEFT: return Keyboard::Scancode::Left;
		case GLFW_KEY_RIGHT: return Keyboard::Scancode::Right;
		case GLFW_KEY_UP: return Keyboard::Scancode::Up;
		case GLFW_KEY_DOWN: return Keyboard::Scancode::Down;
		case GLFW_KEY_KP_0: return Keyboard::Scancode::Numpad0;
		case GLFW_KEY_KP_1: return Keyboard::Scancode::Numpad1;
		case GLFW_KEY_KP_2: return Keyboard::Scancode::Numpad2;
		case GLFW_KEY_KP_3: return Keyboard::Scancode::Numpad3;
		case GLFW_KEY_KP_4: return Keyboard::Scancode::Numpad4;
		case GLFW_KEY_KP_5: return Keyboard::Scancode::Numpad5;
		case GLFW_KEY_KP_6: return Keyboard::Scancode::Numpad6;
		case GLFW_KEY_KP_7: return Keyboard::Scancode::Numpad7;
		case GLFW_KEY_KP_8: return Keyboard::Scancode::Numpad8;
		case GLFW_KEY_KP_9: return Keyboard::Scancode::Numpad9;
		case GLFW_KEY_F1: return Keyboard::Scancode::F1;
		case GLFW_KEY_F2: return Keyboard::Scancode::F2;
		case GLFW_KEY_F3: return Keyboard::Scancode::F3;
		case GLFW_KEY_F4: return Keyboard::Scancode::F4;
		case GLFW_KEY_F5: return Keyboard::Scancode::F5;
		case GLFW_KEY_F6: return Keyboard::Scancode::F6;
		case GLFW_KEY_F7: return Keyboard::Scancode::F7;
		case GLFW_KEY_F8: return Keyboard::Scancode::F8;
		case GLFW_KEY_F9: return Keyboard::Scancode::F9;
		case GLFW_KEY_F10: return Keyboard::Scancode::F10;
		case GLFW_KEY_F11: return Keyboard::Scancode::F11;
		case GLFW_KEY_F12: return Keyboard::Scancode::F12;
		case GLFW_KEY_F13: return Keyboard::Scancode::F13;
		case GLFW_KEY_F14: return Keyboard::Scancode::F14;
		case GLFW_KEY_F15: return Keyboard::Scancode::F15;
		case GLFW_KEY_PAUSE: return Keyboard::Scancode::Pause;
		default: return Keyboard::Scancode::Unknown;
	}
}

/**
 * @brief Maps a GLFW mouse button code to a `Mouse::Button`.
 *
 * @param glfwButton GLFW mouse button code, as received by `mouseButtonCallback`.
 * @param outButton Set to the matching button on success; left untouched otherwise.
 * @return `true` if `glfwButton` maps to a known `Mouse::Button`, `false` for e.g. a GLFW button
 * beyond the five ones this engine exposes.
 */
static bool tryMouseButtonFromGlfw(int glfwButton, Mouse::Button& outButton) {
	switch (glfwButton) {
		case GLFW_MOUSE_BUTTON_LEFT: outButton = Mouse::Button::Left; return true;
		case GLFW_MOUSE_BUTTON_RIGHT: outButton = Mouse::Button::Right; return true;
		case GLFW_MOUSE_BUTTON_MIDDLE: outButton = Mouse::Button::Middle; return true;
		case GLFW_MOUSE_BUTTON_4: outButton = Mouse::Button::Extra1; return true;
		case GLFW_MOUSE_BUTTON_5: outButton = Mouse::Button::Extra2; return true;
		default: return false;
	}
}

void RenderWindow::framebufferSizeCallback(GLFWwindow* nativeWindow, int width, int height) {
	/* glfwPollEvents dispatches the events of every window in the process, so this can fire while a
	 * different window's context is current: glViewport would then resize the wrong framebuffer. */
	RenderWindow* window = static_cast<RenderWindow*>(glfwGetWindowUserPointer(nativeWindow));
	if (window) {
		window->makeContextCurrent();

		/* setFullscreen runs this by hand when GLFW has not delivered it yet; GLFW's own call then
		 * arrives for a size already applied, and must not raise a second Resized. */
		bool sizeChanged = width != window->framebufferWidth || height != window->framebufferHeight;

		window->framebufferWidth = width;
		window->framebufferHeight = height;

		/* Only the default view follows the framebuffer; the active one is left alone so that a
		 * caller's camera survives a resize. A minimized window reports 0x0, which would make a view
		 * that maps nothing, so keep the last usable one. */
		if (width > 0 && height > 0) {
			window->defaultView = viewForSize(width, height);
		}

		/* Only while the window itself is the active render target: a RenderTexture's dimensions don't
		 * change from under it, and touching the viewport then would rescale the rest of that pass.
		 * Rebinding goes through bindRenderTarget, so the pending batch is flushed under the viewport it
		 * was built for, then the active view's own viewport (a split-screen sub-rectangle, not the
		 * whole framebuffer), the scissor's Y-flip and the target size are all re-derived together. */
		if (window->isValid() && window->activeRenderView == &window->currentView && width > 0
				&& height > 0) {
			window->bindRenderTarget(0, width, height, &window->currentView);
		}

		if (sizeChanged) {
			window->enqueueEvent(Event(Event::Resized{ width, height }));
		}
	}
}

void RenderWindow::windowCloseCallback(GLFWwindow* nativeWindow) {
	glfwSetWindowShouldClose(nativeWindow, GLFW_FALSE);

	RenderWindow* window = static_cast<RenderWindow*>(glfwGetWindowUserPointer(nativeWindow));
	if (window) {
		window->enqueueEvent(Event(Event::Closed{}));
	}
}

void RenderWindow::windowFocusCallback(GLFWwindow* nativeWindow, int focused) {
	RenderWindow* window = static_cast<RenderWindow*>(glfwGetWindowUserPointer(nativeWindow));
	if (!window) {
		return;
	}

	if (focused) {
		window->enqueueEvent(Event(Event::FocusGained{}));
	} else {
		window->enqueueEvent(Event(Event::FocusLost{}));
	}
}

void RenderWindow::keyCallback(GLFWwindow* nativeWindow, int key, int /* scancode */, int action, int mods) {
	RenderWindow* window = static_cast<RenderWindow*>(glfwGetWindowUserPointer(nativeWindow));
	if (!window || (action != GLFW_PRESS && action != GLFW_RELEASE && action != GLFW_REPEAT)) {
		return;
	}

	/* GLFW's key code is already physical; the localized key is derived from it here, at the moment
	 * of the press, so a layout switched mid-run is picked up by the very next event. */
	Keyboard::Scancode scancode = scancodeFromGlfw(key);
	Keyboard::Key code = Keyboard::localize(scancode);
	bool alt = (mods & GLFW_MOD_ALT) != 0;
	bool control = (mods & GLFW_MOD_CONTROL) != 0;
	bool shift = (mods & GLFW_MOD_SHIFT) != 0;
	bool system = (mods & GLFW_MOD_SUPER) != 0;

	if (action == GLFW_RELEASE) {
		window->enqueueEvent(Event(Event::KeyReleased{ code, scancode, alt, control, shift, system }));
	} else {
		/* GLFW_PRESS and GLFW_REPEAT both surface as KeyPressed, matching GLFW's default
		 * key-repeat-enabled behaviour; `repeat` tells them apart. */
		window->enqueueEvent(Event(Event::KeyPressed{ code, scancode, alt, control, shift, system,
				action == GLFW_REPEAT }));
	}
}

void RenderWindow::charCallback(GLFWwindow* nativeWindow, unsigned int codepoint) {
	RenderWindow* window = static_cast<RenderWindow*>(glfwGetWindowUserPointer(nativeWindow));
	if (window) {
		window->enqueueEvent(Event(Event::TextEntered{ static_cast<char32_t>(codepoint) }));
	}
}

void RenderWindow::mouseButtonCallback(GLFWwindow* nativeWindow, int button, int action, int /* mods */) {
	RenderWindow* window = static_cast<RenderWindow*>(glfwGetWindowUserPointer(nativeWindow));
	Mouse::Button mappedButton;
	if (!window || !tryMouseButtonFromGlfw(button, mappedButton)) {
		return;
	}

	double x = 0.0;
	double y = 0.0;
	glfwGetCursorPos(nativeWindow, &x, &y);
	Vec2 position = windowToFramebufferPosition(nativeWindow, x, y);

	if (action == GLFW_PRESS) {
		window->enqueueEvent(Event(Event::MouseButtonPressed{ mappedButton, position }));
	} else if (action == GLFW_RELEASE) {
		window->enqueueEvent(Event(Event::MouseButtonReleased{ mappedButton, position }));
	}
}

void RenderWindow::cursorPosCallback(GLFWwindow* nativeWindow, double xpos, double ypos) {
	RenderWindow* window = static_cast<RenderWindow*>(glfwGetWindowUserPointer(nativeWindow));
	if (window) {
		Vec2 position = windowToFramebufferPosition(nativeWindow, xpos, ypos);
		window->enqueueEvent(Event(Event::MouseMoved{ position }));
	}
}

void RenderWindow::scrollCallback(GLFWwindow* nativeWindow, double xoffset, double yoffset) {
	RenderWindow* window = static_cast<RenderWindow*>(glfwGetWindowUserPointer(nativeWindow));
	if (!window) {
		return;
	}

	double x = 0.0;
	double y = 0.0;
	glfwGetCursorPos(nativeWindow, &x, &y);
	Vec2 position = windowToFramebufferPosition(nativeWindow, x, y);

	window->enqueueEvent(Event(Event::MouseWheelScrolled{
			static_cast<float>(xoffset), static_cast<float>(yoffset), position }));
}

void RenderWindow::cursorEnterCallback(GLFWwindow* nativeWindow, int entered) {
	RenderWindow* window = static_cast<RenderWindow*>(glfwGetWindowUserPointer(nativeWindow));
	if (!window) {
		return;
	}

	if (entered) {
		window->enqueueEvent(Event(Event::MouseEntered{}));
	} else {
		window->enqueueEvent(Event(Event::MouseLeft{}));
	}
}

void RenderWindow::joystickCallback(int jid, int event) {
	if (jid < 0) {
		return;
	}

	/* GLFW calls this for every joystick, but Gamepad only speaks the standardized mapping: an
	 * unmapped device answers false to isConnected() and reads as all-buttons-released/all-axes-zero
	 * forever. Announcing it would hand the caller an id the rest of the API denies exists. The
	 * disconnect branch is filtered the same way -- the joystick object stays queryable for the
	 * duration of this callback -- so connect/disconnect stay paired. */
	if (glfwJoystickIsGamepad(jid) != GLFW_TRUE) {
		return;
	}

	unsigned int id = static_cast<unsigned int>(jid);
	for (RenderWindow* window : liveWindows) {
		if (event == GLFW_CONNECTED) {
			window->enqueueEvent(Event(Event::GamepadConnected{id}));
		} else if (event == GLFW_DISCONNECTED) {
			window->enqueueEvent(Event(Event::GamepadDisconnected{id}));
		}
	}
}

static void glfwErrorCallback(int errorCode, const char* description) {
	std::cerr << "[GLFW] error " << errorCode << ": " << description << std::endl;
}

/**
 * @brief Maps a `BlendMode::Factor` to the matching `GL_*` blend factor.
 *
 * @param factor Factor to translate.
 * @return The matching `GL_*` enum.
 */
static GLenum toGlBlendFactor(BlendMode::Factor factor) {
	/* Deliberately no default label: -Wswitch (armed as -Werror=switch by engine/CMakeLists.txt)
	 * then flags a Factor added later without an entry here, instead of letting it silently fall
	 * back to GL_ONE -- the same reasoning as shaderDataTypeInfo's switch in Buffer.cpp. */
	switch (factor) {
		case BlendMode::Factor::Zero: return GL_ZERO;
		case BlendMode::Factor::One: return GL_ONE;
		case BlendMode::Factor::SrcColor: return GL_SRC_COLOR;
		case BlendMode::Factor::OneMinusSrcColor: return GL_ONE_MINUS_SRC_COLOR;
		case BlendMode::Factor::DstColor: return GL_DST_COLOR;
		case BlendMode::Factor::OneMinusDstColor: return GL_ONE_MINUS_DST_COLOR;
		case BlendMode::Factor::SrcAlpha: return GL_SRC_ALPHA;
		case BlendMode::Factor::OneMinusSrcAlpha: return GL_ONE_MINUS_SRC_ALPHA;
		case BlendMode::Factor::DstAlpha: return GL_DST_ALPHA;
		case BlendMode::Factor::OneMinusDstAlpha: return GL_ONE_MINUS_DST_ALPHA;
	}

	return GL_ONE;
}

/**
 * @brief Maps a `BlendMode::Equation` to the matching `GL_*` blend equation.
 *
 * @param equation Equation to translate.
 * @return The matching `GL_*` enum.
 */
static GLenum toGlBlendEquation(BlendMode::Equation equation) {
	/* Deliberately no default label, for the same reason as toGlBlendFactor above. */
	switch (equation) {
		case BlendMode::Equation::Add: return GL_FUNC_ADD;
		case BlendMode::Equation::Subtract: return GL_FUNC_SUBTRACT;
		case BlendMode::Equation::ReverseSubtract: return GL_FUNC_REVERSE_SUBTRACT;
	}

	return GL_FUNC_ADD;
}

/**
 * @brief Maps a `PrimitiveType` to the matching `GL_*` primitive mode.
 *
 * @param type Primitive type to translate.
 * @return The matching `GL_*` enum.
 */
static GLenum toGlPrimitiveType(PrimitiveType type) {
	/* Deliberately no default label, for the same reason as toGlBlendFactor above. */
	switch (type) {
		case PrimitiveType::Points: return GL_POINTS;
		case PrimitiveType::Lines: return GL_LINES;
		case PrimitiveType::LineStrip: return GL_LINE_STRIP;
		case PrimitiveType::Triangles: return GL_TRIANGLES;
		case PrimitiveType::TriangleStrip: return GL_TRIANGLE_STRIP;
		case PrimitiveType::TriangleFan: return GL_TRIANGLE_FAN;
	}

	return GL_POINTS;
}

static const char* QUAD_VERTEX_SOURCE = R"(
#version 330 core

layout(location = 0) in vec3 a_Position;
layout(location = 1) in vec4 a_Color;
layout(location = 2) in vec2 a_TexCoord;
layout(location = 3) in float a_TexIndex;

uniform mat4 u_ViewProjection;

out vec4 v_Color;
out vec2 v_TexCoord;
flat out int v_TexIndex;

void main()
{
	v_Color = a_Color;
	v_TexCoord = a_TexCoord;
	v_TexIndex = int(a_TexIndex);
	gl_Position = u_ViewProjection * vec4(a_Position, 1.0);
}
)";

static const char* QUAD_FRAGMENT_SOURCE = R"(
#version 330 core

layout(location = 0) out vec4 o_Color;

in vec4 v_Color;
in vec2 v_TexCoord;
flat in int v_TexIndex;

uniform sampler2D u_Textures[8];
uniform float u_PremultiplyTexels;

void main()
{
	vec4 texel = vec4(1.0);

	switch (v_TexIndex)
	{
		case 0: texel = texture(u_Textures[0], v_TexCoord); break;
		case 1: texel = texture(u_Textures[1], v_TexCoord); break;
		case 2: texel = texture(u_Textures[2], v_TexCoord); break;
		case 3: texel = texture(u_Textures[3], v_TexCoord); break;
		case 4: texel = texture(u_Textures[4], v_TexCoord); break;
		case 5: texel = texture(u_Textures[5], v_TexCoord); break;
		case 6: texel = texture(u_Textures[6], v_TexCoord); break;
		case 7: texel = texture(u_Textures[7], v_TexCoord); break;
	}

	/* A premultiplied-source blend mode needs the texel's own alpha folded into its RGB; the vertex
	 * color arrives already premultiplied by the caller. */
	texel.rgb *= mix(1.0, texel.a, u_PremultiplyTexels);

	o_Color = v_Color * texel;
}
)";

RenderWindow::RenderWindow(const WindowProps& props) :
		nativeWindow(nullptr), vSync(true), framerateLimit(0), lastFrameTime(0.0),
		maxQuads(std::clamp(props.maxQuads, 1u, MAX_QUADS_LIMIT)), maxVertices(maxQuads * 4),
		maxIndices(maxQuads * 6), activeRenderView(&currentView),
		cullBoundsMin(-std::numeric_limits<float>::infinity(), -std::numeric_limits<float>::infinity()),
		cullBoundsMax(std::numeric_limits<float>::infinity(), std::numeric_limits<float>::infinity()),
		quadVertexCount(0), quadIndexCount(0), textureSlotIndex(1) {
	if (props.maxQuads < 1u || props.maxQuads > MAX_QUADS_LIMIT) {
		std::cerr << "[gl2d] maxQuads (" << props.maxQuads << ") out of range, clamped to "
				<< maxQuads << std::endl;
	}

	if (!create(props)) {
		return;
	}

	if (!initRenderer()) {
		shutdown();
		return;
	}

	/* Before the views are derived: the framebuffer callback this fires refreshes defaultView but
	 * deliberately leaves the active one alone, and at construction there is no caller camera to
	 * preserve -- deriving afterwards would leave currentView sized to the windowed dimensions. */
	if (props.fullscreen) {
		setFullscreen(true);

		/* The callback is not guaranteed to have run by the time glfwSetWindowMonitor returns, and
		 * getWidth()/getHeight() below read what it would have stored. */
		glfwGetFramebufferSize(nativeWindow, &framebufferWidth, &framebufferHeight);
	}

	defaultView = viewForSize(getWidth(), getHeight());
	currentView = defaultView;
	updateCullBounds(currentView);

	/* Matches what bindRenderTarget would set for the window on its first real call: applyScissor
	 * flips Y against this immediately if setScissor is called before the first clear()/display(),
	 * rather than against the 0 it would otherwise start at. */
	activeRenderTargetWidth = getWidth();
	activeRenderTargetHeight = getHeight();
}

RenderWindow::~RenderWindow() {
	/* These GL objects live in this window's context, not in whichever one happens to be current. */
	makeContextCurrent();

	shader.reset();
	quadVertexArray.reset();
	quadVertexBuffer.reset();
	immediateQuadVertexArray.reset();
	immediateQuadVertexBuffer.reset();
	circleVertexArray.reset();
	circleVertexBuffer.reset();
	primitiveVertexArray.reset();
	primitiveVertexBuffer.reset();
	whiteTexture.reset();
	for (std::shared_ptr<Texture2D>& slot : textureSlots) {
		slot.reset();
	}

	shutdown();
}

bool RenderWindow::create(const WindowProps& props) {
	if (!glfwInitialized) {
		glfwSetErrorCallback(glfwErrorCallback);
		if (!glfwInit()) {
			std::cerr << "[gl2d] failed to initialize GLFW" << std::endl;
			return false;
		}

		glfwInitialized = true;

		/* Process-wide, unlike every other callback registered below: see joystickCallback's
		 * documentation for why it is set once here rather than once per window. */
		glfwSetJoystickCallback(joystickCallback);
	}

	/* Resets any hints left set by calling code before this window's own, so creation is hermetic
	 * regardless of what the caller did with glfwWindowHint before constructing a RenderWindow. */
	glfwDefaultWindowHints();

	glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
	glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
	glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
	glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GLFW_TRUE);

	/* Not requested by default on every platform/driver -- needed for Canvas::clip()'s exact-shape
	 * stencil mask (see RenderWindow::beginClipMaskBuild) to have a buffer to write into at all. */
	glfwWindowHint(GLFW_STENCIL_BITS, 8);

	nativeWindow = glfwCreateWindow(props.width, props.height, props.title.c_str(), nullptr, nullptr);
	if (!nativeWindow) {
		std::cerr << "[gl2d] failed to create GLFW window" << std::endl;

		/* GLFW was initialized just above (or by an earlier window); don't leave it running when no
		 * window is left to shut it down. */
		if (windowCount == 0) {
			glfwTerminate();
			glfwInitialized = false;
		}

		return false;
	}

	++windowCount;

	glfwMakeContextCurrent(nativeWindow);
	currentContextWindow = this;

	glfwGetFramebufferSize(nativeWindow, &framebufferWidth, &framebufferHeight);

	if (!gladLoadGL((GLADloadfunc) glfwGetProcAddress)) {
		std::cerr << "[gl2d] failed to load OpenGL functions" << std::endl;
		shutdown();
		return false;
	}

	glfwSetWindowUserPointer(nativeWindow, this);
	glfwSetFramebufferSizeCallback(nativeWindow, framebufferSizeCallback);
	glfwSetWindowCloseCallback(nativeWindow, windowCloseCallback);
	glfwSetWindowFocusCallback(nativeWindow, windowFocusCallback);
	glfwSetKeyCallback(nativeWindow, keyCallback);
	glfwSetCharCallback(nativeWindow, charCallback);
	glfwSetMouseButtonCallback(nativeWindow, mouseButtonCallback);
	glfwSetCursorPosCallback(nativeWindow, cursorPosCallback);
	glfwSetScrollCallback(nativeWindow, scrollCallback);
	glfwSetCursorEnterCallback(nativeWindow, cursorEnterCallback);

	setVSync(vSync);

	contextId = nextContextId++;
	liveWindows.push_back(this);

	return true;
}

bool RenderWindow::isValid() const {
	return nativeWindow != nullptr && shader != nullptr;
}

void RenderWindow::shutdown() {
	if (nativeWindow) {
		glfwDestroyWindow(nativeWindow);
		nativeWindow = nullptr;

		if (currentContextWindow == this) {
			currentContextWindow = nullptr;
		}

		liveWindows.erase(std::remove(liveWindows.begin(), liveWindows.end(), this),
				liveWindows.end());

		--windowCount;
		if (windowCount == 0) {
			glfwTerminate();
			glfwInitialized = false;
		}
	}
}

void RenderWindow::makeContextCurrent() const {
	if (!nativeWindow || currentContextWindow == this) {
		return;
	}

	glfwMakeContextCurrent(nativeWindow);
	currentContextWindow = this;
}

RenderWindow* RenderWindow::findLiveWindow(const RenderWindow* candidate) {
	for (RenderWindow* window : liveWindows) {
		if (window == candidate) {
			return window;
		}
	}

	return nullptr;
}

RenderWindow* RenderWindow::getContextWindow() {
	return findLiveWindow(currentContextWindow);
}

void RenderWindow::releaseRenderTarget(const RenderTexture& target) {
	makeContextCurrent();

	if (activeRenderView == &target.view) {
		/* Flushes what was batched for the target while it still exists, then rebinds the window. */
		if (isValid()) {
			setRenderTarget();
		} else {
			activeRenderView = &currentView;
			activeFramebufferId = 0;
		}
	}

	/* bindRenderTarget only toggles the stencil test; the id itself must be forgotten, or GL handing
	 * the same name to the next framebuffer would make it inherit a mask it never built. */
	if (target.rendererId != 0 && clipMaskFramebuffer == target.rendererId) {
		clipMaskFramebuffer.reset();
	}
}

void RenderWindow::enqueueEvent(const Event& event) {
	if (event.is<Event::MouseMoved>() && !eventQueue.empty()
			&& eventQueue.back().is<Event::MouseMoved>()) {
		eventQueue.back() = event;
		return;
	}

	/* Releases are never dropped: the press they pair with is already in the queue (or was consumed),
	 * and losing the release leaves a caller tracking held keys/buttons stuck on. They are bounded by
	 * the user's own release rate, not by key-repeat or mouse traffic. */
	bool isRelease = event.is<Event::KeyReleased>() || event.is<Event::MouseButtonReleased>();
	if (eventQueue.size() >= MAX_QUEUED_EVENTS && !event.is<Event::Closed>() && !isRelease) {
		return;
	}

	eventQueue.push(event);
}

void RenderWindow::claimPrimitiveCache(PrimitiveCache& cache) {
	if (cache.contextId == contextId) {
		return;
	}

	if (cache.vertexArray || cache.vertexBuffer) {
		RenderWindow* previousOwner = nullptr;
		for (RenderWindow* window : liveWindows) {
			if (window->contextId == cache.contextId) {
				previousOwner = window;
				break;
			}
		}

		if (previousOwner) {
			/* Deleting a GL name acts on the current context, so the old objects go while their own
			 * context is the one current. */
			previousOwner->makeContextCurrent();
			cache.vertexArray.reset();
			cache.vertexBuffer.reset();
			makeContextCurrent();
		} else {
			/* The owning context is gone and took the objects with it. Running their destructors here
			 * would delete those names in *this* context, which may use them for something else, so
			 * the wrappers are deliberately abandoned: a few bytes of CPU memory, no GL object. */
			new std::shared_ptr<VertexArray>(std::move(cache.vertexArray));
			new std::shared_ptr<VertexBuffer>(std::move(cache.vertexBuffer));
		}
	}

	cache.vertexArray.reset();
	cache.vertexBuffer.reset();
	cache.vertexCapacity = 0;
	cache.hasData = false;
	cache.contextId = contextId;
}

float RenderWindow::pixelsToWorld(float pixels) const {
	Vec2 size = activeRenderView->getSize();
	float viewportWidth = activeRenderView->getViewportSize().x * static_cast<float>(activeRenderTargetWidth);
	float viewportHeight = activeRenderView->getViewportSize().y * static_cast<float>(activeRenderTargetHeight);
	if (viewportWidth <= 0.0f || viewportHeight <= 0.0f) {
		return 0.0f;
	}

	return pixels * std::max(std::abs(size.x) / viewportWidth, std::abs(size.y) / viewportHeight);
}

BufferLayout RenderWindow::vertex2DLayout() {
	BufferLayout layout = {
		{ ShaderDataType::Float3, "a_Position" },
		{ ShaderDataType::UByte4, "a_Color", true },
		{ ShaderDataType::Float2, "a_TexCoord" },
		{ ShaderDataType::Float, "a_TexIndex" },
	};

	/* The layout above and Vertex2D describe the same bytes twice: the CPU writes at
	 * sizeof(Vertex2D) intervals, the GPU reads at layout.getStride(). The static_asserts next to
	 * Vertex2D pin its offsets; this one catches a layout entry edited without the struct. */
	assert(layout.getStride() == sizeof(Vertex2D));

	return layout;
}

bool RenderWindow::initRenderer() {
	shader = std::make_shared<Shader>(QUAD_VERTEX_SOURCE, QUAD_FRAGMENT_SOURCE);
	if (!shader->isValid()) {
		std::cerr << "[gl2d] failed to build the shared shader; the window will not render"
				<< std::endl;
		shader.reset();
		return false;
	}

	BufferLayout vertexLayout = vertex2DLayout();

	quadVertexArray = std::make_shared<VertexArray>();
	quadVertexBuffer = std::make_shared<VertexBuffer>(static_cast<uint32_t>(maxVertices * sizeof(Vertex2D)));
	quadVertexBuffer->setLayout(vertexLayout);
	quadVertexArray->addVertexBuffer(quadVertexBuffer);
	quadVertexBufferBase.resize(maxVertices);

	std::vector<uint32_t> quadIndices(maxIndices);
	uint32_t offset = 0;
	for (uint32_t i = 0; i < maxIndices; i += 6) {
		quadIndices[i + 0] = offset + 0;
		quadIndices[i + 1] = offset + 1;
		quadIndices[i + 2] = offset + 2;
		quadIndices[i + 3] = offset + 2;
		quadIndices[i + 4] = offset + 3;
		quadIndices[i + 5] = offset + 0;
		offset += 4;
	}
	std::shared_ptr<IndexBuffer> quadIndexBuffer = std::make_shared<IndexBuffer>(quadIndices.data(),
			maxIndices);
	quadVertexArray->setIndexBuffer(quadIndexBuffer);

	/* Shares quadIndexBuffer -- a GL buffer can be bound as the element array of more than one VAO,
	 * and the four indices needed for one quad are the first four of any maxQuads-sized index buffer
	 * -- so drawQuadImmediate doesn't force-flush and reuse the full-sized batch buffer for 4 vertices. */
	immediateQuadVertexArray = std::make_shared<VertexArray>();
	immediateQuadVertexBuffer = std::make_shared<VertexBuffer>(static_cast<uint32_t>(4 * sizeof(Vertex2D)));
	immediateQuadVertexBuffer->setLayout(vertexLayout);
	immediateQuadVertexArray->addVertexBuffer(immediateQuadVertexBuffer);
	immediateQuadVertexArray->setIndexBuffer(quadIndexBuffer);

	circleVertexArray = std::make_shared<VertexArray>();
	circleVertexBuffer = std::make_shared<VertexBuffer>(
			static_cast<uint32_t>((MAX_CIRCLE_POINTS + 2) * sizeof(Vertex2D)));
	circleVertexBuffer->setLayout(vertexLayout);
	circleVertexArray->addVertexBuffer(circleVertexBuffer);
	circleVertices.reserve(MAX_CIRCLE_POINTS + 2);

	whiteTexture = std::make_shared<Texture2D>(1, 1);
	uint32_t whitePixel = 0xffffffff;
	whiteTexture->setData(&whitePixel, sizeof(uint32_t));
	textureSlots[0] = whiteTexture;

	int samplers[MAX_TEXTURE_SLOTS];
	for (uint32_t i = 0; i < MAX_TEXTURE_SLOTS; ++i) {
		samplers[i] = static_cast<int>(i);
	}
	shader->setIntArray("u_Textures", samplers, MAX_TEXTURE_SLOTS);

	/* Left enabled at all times; BlendMode::NONE emulates "no blending" through its factors (source
	 * replaces destination outright) rather than disabling GL_BLEND. */
	glEnable(GL_BLEND);
	applyBlendMode(BlendMode::ALPHA);

	return true;
}

bool RenderWindow::shouldClose() const {
	if (!nativeWindow) {
		return true;
	}

	return glfwWindowShouldClose(nativeWindow) != 0;
}

void RenderWindow::close() {
	if (!nativeWindow) {
		return;
	}

	glfwSetWindowShouldClose(nativeWindow, GLFW_TRUE);
}

void RenderWindow::setVSync(bool enabled) {
	vSync = enabled;

	if (!nativeWindow) {
		return;
	}

	/* glfwSwapInterval applies to the current context. */
	makeContextCurrent();
	glfwSwapInterval(enabled ? 1 : 0);
}

bool RenderWindow::isVSync() const {
	return vSync;
}

void RenderWindow::setFramerateLimit(uint32_t limit) {
	framerateLimit = limit;
}

uint32_t RenderWindow::getFramerateLimit() const {
	return framerateLimit;
}

int RenderWindow::getWidth() const {
	return framebufferWidth;
}

int RenderWindow::getHeight() const {
	return framebufferHeight;
}

GLFWwindow* RenderWindow::getNativeWindow() const {
	return nativeWindow;
}

void RenderWindow::setFullscreen(bool fullscreenEnabled) {
	if (!nativeWindow || fullscreenEnabled == fullscreen) {
		return;
	}

	makeContextCurrent();

	/* Same reason setView flushes: the framebuffer callback this switch fires resets glViewport, and
	 * quads batched beforehand were submitted against the previous size. Unlike an OS-driven resize,
	 * which arrives inside pollEvent, this is caller-invoked and can land between two draws. */
	flushQuadBatch();

	if (fullscreenEnabled) {
		/* Only the fullscreen direction needs a monitor; going back to windowed must stay possible
		 * even when the primary one has just been unplugged, or the window would be stuck. */
		GLFWmonitor* monitor = glfwGetPrimaryMonitor();
		if (!monitor) {
			std::cerr << "[gl2d] no primary monitor available; cannot switch to fullscreen"
					<< std::endl;
			return;
		}

		/* glfwGetVideoMode returns null if the query fails, or if the monitor was disconnected
		 * between the two calls -- the very race the check above anticipates. */
		const GLFWvidmode* mode = glfwGetVideoMode(monitor);
		if (!mode) {
			std::cerr << "[gl2d] no video mode available for the primary monitor; cannot switch to "
					"fullscreen" << std::endl;
			return;
		}

		/* Captured here rather than once at construction, so a window the user has since moved or
		 * resized restores to where it actually was, not where WindowProps first put it. */
		glfwGetWindowPos(nativeWindow, &windowedX, &windowedY);
		glfwGetWindowSize(nativeWindow, &windowedWidth, &windowedHeight);

		glfwSetWindowMonitor(nativeWindow, monitor, 0, 0, mode->width, mode->height,
				mode->refreshRate);
	} else {
		glfwSetWindowMonitor(nativeWindow, nullptr, windowedX, windowedY, windowedWidth,
				windowedHeight, 0);
	}

	fullscreen = fullscreenEnabled;

	/* The framebuffer callback normally ran during the call above, but GLFW does not promise it has
	 * by the time glfwSetWindowMonitor returns (the constructor's fullscreen path relies on the same
	 * doubt). If the size is still the old one, run the callback's own logic now, so getWidth() and
	 * getHeight() -- and the default view, viewport and scissor derived from them -- are right for a
	 * draw issued before the next pollEvent. Skipped when already up to date, which avoids a second
	 * Resized event. */
	int newFramebufferWidth = 0;
	int newFramebufferHeight = 0;
	glfwGetFramebufferSize(nativeWindow, &newFramebufferWidth, &newFramebufferHeight);
	if (newFramebufferWidth != framebufferWidth || newFramebufferHeight != framebufferHeight) {
		framebufferSizeCallback(nativeWindow, newFramebufferWidth, newFramebufferHeight);
	}

	/* glfwSetWindowMonitor can drop the swap interval when it changes the window's monitor/refresh
	 * rate (observed on Windows); reapplying keeps setVSync's contract intact across the switch. */
	glfwSwapInterval(vSync ? 1 : 0);
}

bool RenderWindow::isFullscreen() const {
	return fullscreen;
}

void RenderWindow::toggleFullscreen() {
	setFullscreen(!fullscreen);
}

void RenderWindow::setView(const View& newView) {
	if (isValid()) {
		makeContextCurrent();

		/* Flushed before currentView changes: those quads were submitted under the previous view, and
		 * flushQuadBatch uploads whichever view is current when it runs. */
		flushQuadBatch();
	}

	currentView = newView;

	/* Only when the window is the active render target: activeRenderView may currently point at a
	 * RenderTexture's own view instead (drawing redirected there via setRenderTarget/clear(target,
	 * ...)), in which case that view's cull bounds must stay as they are until it becomes active
	 * again. */
	if (activeRenderView == &currentView) {
		updateCullBounds(currentView);
	}
}

void RenderWindow::setView(RenderTexture& target, const View& newView) {
	if (isValid()) {
		makeContextCurrent();

		/* Same reasoning as setView(const View&): lock in the old view for whatever is already
		 * batched for target before changing it. */
		flushQuadBatch();
	}

	target.view = newView;

	/* Same reasoning as setView(const View&): only refresh the cache if target is the render target
	 * currently active, i.e. subsequent draws would actually use this view before the next
	 * bindRenderTarget call refreshes it anyway. */
	if (activeRenderView == &target.view) {
		updateCullBounds(target.view);
	}
}

const View& RenderWindow::getView() const {
	return currentView;
}

const View& RenderWindow::getDefaultView() const {
	return defaultView;
}

Vec2 RenderWindow::mapPixelToCoords(const Vec2& pixel) const {
	return mapPixelToCoords(pixel, currentView);
}

Vec2 RenderWindow::mapPixelToCoords(const Vec2& pixel, const View& view) const {
	int width = getWidth();
	int height = getHeight();
	if (width <= 0 || height <= 0) {
		return Vec2();
	}

	/* Pixel space (top-left origin, Y down) to normalized device coordinates (centre origin, Y up),
	 * then back through the view. */
	Vec2 viewportPosition;
	Vec2 viewportSize;
	resolveViewportPixels(view, width, height, viewportPosition, viewportSize);
	if (viewportSize.x == 0.0f || viewportSize.y == 0.0f) {
		return Vec2();
	}

	Vec4 normalized(
			-1.0f + 2.0f * (pixel.x - viewportPosition.x) / viewportSize.x,
			1.0f - 2.0f * (pixel.y - viewportPosition.y) / viewportSize.y,
			0.0f, 1.0f);

	Vec4 world = view.getInverseViewProjectionMatrix() * normalized;
	return Vec2(world.x, world.y);
}

Vec2 RenderWindow::mapCoordsToPixel(const Vec2& point) const {
	return mapCoordsToPixel(point, currentView);
}

Vec2 RenderWindow::mapCoordsToPixel(const Vec2& point, const View& view) const {
	/* Same degenerate case, and same answer, as mapPixelToCoords: a minimized window has no pixels to
	 * map to, and resolveViewportPixels would scale by a zero framebuffer size. */
	int width = getWidth();
	int height = getHeight();
	if (width <= 0 || height <= 0) {
		return Vec2();
	}

	Vec4 clip = view.getViewProjectionMatrix() * Vec4(Vec3(point, 0.0f), 1.0f);

	Vec2 viewportPosition;
	Vec2 viewportSize;
	resolveViewportPixels(view, width, height, viewportPosition, viewportSize);

	return Vec2(
			viewportPosition.x + (clip.x + 1.0f) * 0.5f * viewportSize.x,
			viewportPosition.y + (1.0f - clip.y) * 0.5f * viewportSize.y);
}

Vec2 RenderWindow::mapCoordsToActiveTargetPixel(const Vec2& point) const {
	/* Same degenerate case as mapCoordsToPixel: no pixels to map to. */
	if (activeRenderTargetWidth <= 0 || activeRenderTargetHeight <= 0) {
		return Vec2();
	}

	Vec4 clip = activeRenderView->getViewProjectionMatrix() * Vec4(Vec3(point, 0.0f), 1.0f);

	Vec2 viewportPosition;
	Vec2 viewportSize;
	resolveViewportPixels(*activeRenderView, activeRenderTargetWidth, activeRenderTargetHeight,
			viewportPosition, viewportSize);

	return Vec2(
			viewportPosition.x + (clip.x + 1.0f) * 0.5f * viewportSize.x,
			viewportPosition.y + (1.0f - clip.y) * 0.5f * viewportSize.y);
}

void RenderWindow::setScissor(const IntRect& rect) {
	if (isValid()) {
		makeContextCurrent();

		/* Flushed before scissorRect changes: those quads were submitted expecting the previous
		 * rectangle (or no scissor at all), and flushQuadBatch draws with whatever is current when it
		 * runs -- the same reasoning setView follows. */
		flushQuadBatch();
	}

	/* Unlike IntRect's other use (Sprite::setTextureRect), a negative extent has no meaning here --
	 * glScissor rejects it outright (GL_INVALID_VALUE) and leaves the previous scissor box in place,
	 * which would misattribute the error to whatever glGetError() check happens to run next. Clamp
	 * instead of passing it through. */
	if (rect.width < 0 || rect.height < 0) {
		std::cerr << "[gl2d] RenderWindow::setScissor: negative width/height (" << rect.width << ", "
				<< rect.height << ") clamped to 0" << std::endl;
	}
	scissorRect = IntRect(rect.left, rect.top, std::max(rect.width, 0), std::max(rect.height, 0));

	if (isValid()) {
		applyScissor();
	}
}

void RenderWindow::resetScissor() {
	if (isValid()) {
		makeContextCurrent();
		flushQuadBatch();
	}

	scissorRect.reset();

	if (isValid()) {
		applyScissor();
	}
}

std::optional<IntRect> RenderWindow::getScissor() const {
	return scissorRect;
}

void RenderWindow::readPixels(const IntRect& rect, uint8_t* outRgba) {
	if (!isValid() || rect.width <= 0 || rect.height <= 0) {
		return;
	}

	/* Clamp to the active target's own bounds -- glReadPixels has no defined result for a region
	 * partly outside the framebuffer, so the part of outRgba corresponding to whatever falls
	 * outside is simply never written (see this method's own documentation). */
	int clampedLeft = std::max(rect.left, 0);
	int clampedTop = std::max(rect.top, 0);
	int clampedRight = std::min(rect.left + rect.width, activeRenderTargetWidth);
	int clampedBottom = std::min(rect.top + rect.height, activeRenderTargetHeight);
	if (clampedRight <= clampedLeft || clampedBottom <= clampedTop) {
		return;
	}

	makeContextCurrent();
	flushQuadBatch();

	int clampedWidth = clampedRight - clampedLeft;
	int clampedHeight = clampedBottom - clampedTop;

	std::vector<uint8_t> bottomUpPixels(static_cast<std::size_t>(clampedWidth) * clampedHeight * 4);

	int previousPackAlignment = 4;
	glGetIntegerv(GL_PACK_ALIGNMENT, &previousPackAlignment);
	glPixelStorei(GL_PACK_ALIGNMENT, 1);

	/* glReadPixels takes a bottom-left-origin position, the same flip applyScissor already applies
	 * to glScissor's -- clampedTop/clampedBottom are top-left-origin, Y-down. */
	int glY = activeRenderTargetHeight - (clampedTop + clampedHeight);
	glReadPixels(clampedLeft, glY, clampedWidth, clampedHeight, GL_RGBA, GL_UNSIGNED_BYTE,
			bottomUpPixels.data());

	glPixelStorei(GL_PACK_ALIGNMENT, previousPackAlignment);

	/* glReadPixels's own row 0 is the *bottom* of the rectangle it read; flip while copying each row
	 * into outRgba, whose row 0 is the *top* of the full (unclamped) rectangle requested -- the same
	 * top-left-origin, Y-down convention every other pixel rectangle in this engine's public API
	 * uses. Also places each row at its clamped offset within outRgba's full extent, in case the
	 * request's left/top edge fell outside the target and got clamped inward. */
	std::size_t destRowBytes = static_cast<std::size_t>(rect.width) * 4;
	std::size_t sourceRowBytes = static_cast<std::size_t>(clampedWidth) * 4;
	int destColumnOffset = clampedLeft - rect.left;
	for (int sourceRow = 0; sourceRow < clampedHeight; ++sourceRow) {
		int topDownRow = clampedHeight - 1 - sourceRow;
		int destRow = (clampedTop - rect.top) + topDownRow;
		const uint8_t* sourceRowPtr = bottomUpPixels.data()
				+ static_cast<std::size_t>(sourceRow) * sourceRowBytes;
		uint8_t* destRowPtr = outRgba + static_cast<std::size_t>(destRow) * destRowBytes
				+ static_cast<std::size_t>(destColumnOffset) * 4;
		std::memcpy(destRowPtr, sourceRowPtr, sourceRowBytes);
	}
}

void RenderWindow::writePixels(const IntRect& rect, const uint8_t* rgba) {
	if (!isValid() || rect.width <= 0 || rect.height <= 0) {
		return;
	}

	int clampedLeft = std::max(rect.left, 0);
	int clampedTop = std::max(rect.top, 0);
	int clampedRight = std::min(rect.left + rect.width, activeRenderTargetWidth);
	int clampedBottom = std::min(rect.top + rect.height, activeRenderTargetHeight);
	if (clampedRight <= clampedLeft || clampedBottom <= clampedTop) {
		return;
	}

	makeContextCurrent();
	flushQuadBatch();

	int clampedWidth = clampedRight - clampedLeft;
	int clampedHeight = clampedBottom - clampedTop;

	/* The target this blits into: whichever framebuffer bindRenderTarget last bound, read back
	 * rather than tracked separately since nothing else in this class needs to know it outside this
	 * call. */
	int destinationFramebuffer = 0;
	glGetIntegerv(GL_FRAMEBUFFER_BINDING, &destinationFramebuffer);

	/* A throwaway texture holding rgba's clamped sub-rectangle, read directly out of the caller's
	 * buffer via GL_UNPACK_ROW_LENGTH/SKIP_PIXELS/SKIP_ROWS rather than a manual sub-copy loop. */
	uint32_t sourceTexture = 0;
	glGenTextures(1, &sourceTexture);
	glBindTexture(GL_TEXTURE_2D, sourceTexture);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);

	int previousUnpackAlignment = 4;
	glGetIntegerv(GL_UNPACK_ALIGNMENT, &previousUnpackAlignment);
	int previousRowLength = 0;
	glGetIntegerv(GL_UNPACK_ROW_LENGTH, &previousRowLength);
	int previousSkipPixels = 0;
	glGetIntegerv(GL_UNPACK_SKIP_PIXELS, &previousSkipPixels);
	int previousSkipRows = 0;
	glGetIntegerv(GL_UNPACK_SKIP_ROWS, &previousSkipRows);

	glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
	glPixelStorei(GL_UNPACK_ROW_LENGTH, rect.width);
	glPixelStorei(GL_UNPACK_SKIP_PIXELS, clampedLeft - rect.left);
	glPixelStorei(GL_UNPACK_SKIP_ROWS, clampedTop - rect.top);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, clampedWidth, clampedHeight, 0, GL_RGBA,
			GL_UNSIGNED_BYTE, rgba);

	glPixelStorei(GL_UNPACK_ALIGNMENT, previousUnpackAlignment);
	glPixelStorei(GL_UNPACK_ROW_LENGTH, previousRowLength);
	glPixelStorei(GL_UNPACK_SKIP_PIXELS, previousSkipPixels);
	glPixelStorei(GL_UNPACK_SKIP_ROWS, previousSkipRows);
	glBindTexture(GL_TEXTURE_2D, 0);

	uint32_t sourceFramebuffer = 0;
	glGenFramebuffers(1, &sourceFramebuffer);
	glBindFramebuffer(GL_FRAMEBUFFER, sourceFramebuffer);
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, sourceTexture, 0);

	/* The real API's putImageData ignores the current clip entirely; glBlitFramebuffer instead
	 * respects the destination scissor rectangle (and would respect the stencil test if its mask
	 * included it), so both are switched off for the copy and restored right after. */
	bool scissorWasEnabled = glIsEnabled(GL_SCISSOR_TEST) == GL_TRUE;
	bool stencilWasEnabled = glIsEnabled(GL_STENCIL_TEST) == GL_TRUE;
	glDisable(GL_SCISSOR_TEST);
	glDisable(GL_STENCIL_TEST);

	glBindFramebuffer(GL_READ_FRAMEBUFFER, sourceFramebuffer);
	glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<uint32_t>(destinationFramebuffer));

	/* sourceTexture's row 0 (rgba's own top row) was uploaded as texel row 0, which a blit reads at
	 * GL y = 0 -- the low end of the source range below. The destination range is given the other
	 * way around (high end first) so that low source Y, the source image's top row, lands at the
	 * *top* of the destination rectangle in this engine's top-left-origin convention -- the same
	 * flip applyScissor/readPixels apply, just expressed as a reversed blit range instead of a
	 * reversed loop, since a blit has no separate "flip" flag to ask for one directly. */
	glBlitFramebuffer(0, 0, clampedWidth, clampedHeight, clampedLeft,
			activeRenderTargetHeight - clampedTop, clampedLeft + clampedWidth,
			activeRenderTargetHeight - (clampedTop + clampedHeight), GL_COLOR_BUFFER_BIT,
			GL_NEAREST);

	if (scissorWasEnabled) {
		glEnable(GL_SCISSOR_TEST);
	}
	if (stencilWasEnabled) {
		glEnable(GL_STENCIL_TEST);
	}

	/* Rebinding via GL_FRAMEBUFFER resets both the read and draw binding points together, matching
	 * every other method in this class, which never leaves them pointing at two different targets. */
	glBindFramebuffer(GL_FRAMEBUFFER, static_cast<uint32_t>(destinationFramebuffer));

	glDeleteFramebuffers(1, &sourceFramebuffer);
	glDeleteTextures(1, &sourceTexture);
}

void RenderWindow::applyScissor() {
	if (!scissorRect) {
		glDisable(GL_SCISSOR_TEST);
		return;
	}

	glEnable(GL_SCISSOR_TEST);
	glScissor(scissorRect->left,
			activeRenderTargetHeight - (scissorRect->top + scissorRect->height),
			scissorRect->width, scissorRect->height);
}

void RenderWindow::clear(const Color& color) {
	if (!isValid()) {
		return;
	}

	makeContextCurrent();
	bindRenderTarget(0, getWidth(), getHeight(), &currentView);
	clearBoundTarget(color);
}

void RenderWindow::clearBoundTarget(const Color& color) {
	Vec4 clearColor = color.toVec4();
	glClearColor(clearColor.x, clearColor.y, clearColor.z, clearColor.w);
	glClearStencil(0);
	/* glClear is subject to the stencil write mask. endClipMaskBuild() leaves it at 0x00 once a clip
	 * mask has been built, so without restoring it here first, GL_STENCIL_BUFFER_BIT below would be a
	 * silent no-op from the first Canvas::clip() of the application onward. */
	glStencilMask(0xFF);

	/* glClear is subject to the scissor test too: bindRenderTarget just re-applied it, so a rectangle
	 * left by an unrestored Canvas::clip() or a forgotten setScissor would erase only that region and
	 * leave the previous frame's pixels everywhere else. A clear wipes the whole target. */
	glDisable(GL_SCISSOR_TEST);
	glClear(GL_COLOR_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
	++clearCount;
	applyScissor();

	/* Disables the exact-shape clip *test*, independent of the buffer clear just above: leaving a
	 * stale GL_STENCIL_TEST (from an active Canvas::clip() at the end of the previous frame, or one
	 * left active by an app that never called Canvas::restore() back to it) enabled against a
	 * freshly-zeroed buffer would silently reject every fragment of every draw this frame, until
	 * something calls Canvas::clip()/restore() again to rebuild it -- worse than simply not clipping
	 * at all. Canvas::rebuildClipMask() re-enables it (via endClipMaskBuild) the moment a fresh
	 * Canvas::clip()/restore() call needs to, which every example in this engine already does once
	 * per frame per clipped shape. */
	glDisable(GL_STENCIL_TEST);
	if (clipMaskFramebuffer == activeFramebufferId) {
		clipMaskFramebuffer.reset();
	}

	startQuadBatch();
}

void RenderWindow::clear(RenderTexture& target, const Color& color) {
	if (!isValid() || !target.isValid()) {
		return;
	}

	makeContextCurrent();
	bindRenderTarget(target.getRendererId(), static_cast<int>(target.getWidth()),
			static_cast<int>(target.getHeight()), &target.view);
	clearBoundTarget(color);
}

void RenderWindow::beginClipMaskBuild() {
	if (!isValid()) {
		return;
	}

	makeContextCurrent();
	flushQuadBatch();

	glEnable(GL_STENCIL_TEST);
	glStencilMask(0xFF);
	glClearStencil(0);
	glClear(GL_STENCIL_BUFFER_BIT);
	glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
}

void RenderWindow::addClipMaskLayer(const Mat4& transform, const Vertex* vertices, std::size_t count,
		int previousDepth) {
	if (!isValid()) {
		return;
	}

	makeContextCurrent();

	/* GL_EQUAL against exactly the depth every earlier layer left the still-inside-every-clip region
	 * at, combined with GL_INCR on pass, raises that region to previousDepth + 1 wherever this
	 * layer's own geometry also covers it -- intersection, done by the stencil test itself rather
	 * than any CPU-side polygon math. Safe from the sibling-clip corruption a persistent counter
	 * would risk (two unrelated save()/clip()/restore() blocks both starting from depth 0) because
	 * beginClipMaskBuild() just cleared the whole buffer to 0 for this rebuild: nothing but the
	 * layers this same rebuild has written so far can hold any nonzero value yet. */
	glStencilFunc(GL_EQUAL, previousDepth, 0xFF);
	glStencilOp(GL_KEEP, GL_KEEP, GL_INCR);
	drawPrimitives(transform, vertices, count, PrimitiveType::Triangles, nullptr, BlendMode::NONE);
}

void RenderWindow::endClipMaskBuild(int depth) {
	if (!isValid()) {
		return;
	}

	makeContextCurrent();
	glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
	glStencilMask(0x00);

	if (depth <= 0) {
		glDisable(GL_STENCIL_TEST);
		clipMaskFramebuffer.reset();
		return;
	}

	/* Remembered so bindRenderTarget can suspend the test on any other target and resume it on this
	 * one: the mask only exists in this framebuffer's stencil buffer. */
	clipMaskFramebuffer = activeFramebufferId;
	clipMaskDepth = depth;

	/* glStencilFunc's comparison reads as "ref `func` stencil", the opposite order the "depth
	 * `>=` stencil" name GL_GEQUAL suggests -- GL_LEQUAL (ref <= stencil) is the one that actually
	 * means "this pixel's stencil value is at least this layer's depth", i.e. still inside every
	 * clip layer down to this one. */
	glStencilFunc(GL_LEQUAL, depth, 0xFF);
	glStencilOp(GL_KEEP, GL_KEEP, GL_KEEP);
}

void RenderWindow::draw(const Drawable& drawable, const RenderStates& states) {
	if (!isValid()) {
		return;
	}

	/* A custom-shader batch must not outlive the draw that filled it. The batch defers its draw call,
	 * while a custom shader's uniforms are set by the drawable (or by the caller right before this)
	 * and read only when that call finally happens -- so deferring is safe exactly as long as nothing
	 * else can touch the shader in between. Flushing on the way in and on the way out narrows the
	 * window to this one drawable, nested draws included. The default-shader batch is deliberately
	 * left alone: it has no such state and must keep accumulating across drawables. */
	flushCustomShaderBatch();

	bool wasInsideDrawableDraw = insideDrawableDraw;
	insideDrawableDraw = true;
	drawable.draw(*this, states);
	insideDrawableDraw = wasInsideDrawableDraw;

	flushCustomShaderBatch();
}

void RenderWindow::display() {
	if (!isValid()) {
		return;
	}

	makeContextCurrent();

	/* Flushes whatever was pending (into whichever target was actually active) and rebinds the
	 * window's own framebuffer, so display() presents correctly even if the caller forgot
	 * display(target) for a RenderTexture left active earlier in the frame. */
	bindRenderTarget(0, getWidth(), getHeight(), &currentView);

	glfwSwapBuffers(nativeWindow);

	if (framerateLimit > 0) {
		/* lastFrameTime was left at the end of the previous display() call (or 0.0 on the very first
		 * one, which makes remaining negative below and simply skips sleeping for that frame). */
		double frameDuration = 1.0 / static_cast<double>(framerateLimit);
		double remaining = frameDuration - (glfwGetTime() - lastFrameTime);
		if (remaining > 0.0) {
			sleepPrecisely(remaining);
		}
	}

	lastFrameTime = glfwGetTime();
}

void RenderWindow::display(RenderTexture& target) {
	if (!isValid() || !target.isValid()) {
		return;
	}

	makeContextCurrent();

	/* flushQuadBatch always flushes into whichever framebuffer is currently bound, whatever target
	 * says: without this check, display(target) on a target that isn't the active render target
	 * would silently push the pending batch into some other target instead. */
	assert(activeRenderView == &target.view
			&& "display(target) called on a target that is not the active render target");

#ifndef NDEBUG
	/* Defense in depth against the pointer check above: activeRenderView tracks which View
	 * bindRenderTarget was last told to use, not which framebuffer is actually bound -- anything that
	 * rebinds GL_FRAMEBUFFER behind bindRenderTarget's back (e.g. a RenderTexture constructed mid-frame,
	 * see RenderTexture.cpp) would leave the pointer check passing while the real FBO binding has
	 * drifted. */
	int boundFramebuffer = 0;
	glGetIntegerv(GL_FRAMEBUFFER_BINDING, &boundFramebuffer);
	assert(static_cast<uint32_t>(boundFramebuffer) == target.getRendererId()
			&& "display(target) called while a different framebuffer is actually bound");
#endif

	flushQuadBatch();
}

void RenderWindow::setRenderTarget(RenderTexture& target) {
	if (!isValid() || !target.isValid()) {
		return;
	}

	makeContextCurrent();
	bindRenderTarget(target.getRendererId(), static_cast<int>(target.getWidth()),
			static_cast<int>(target.getHeight()), &target.view);
}

void RenderWindow::setRenderTarget() {
	if (!isValid()) {
		return;
	}

	makeContextCurrent();
	bindRenderTarget(0, getWidth(), getHeight(), &currentView);
}

std::optional<Event> RenderWindow::pollEvent() {
	if (!isValid()) {
		return std::nullopt;
	}

	/* glfwPollEvents dispatches every GLFW window's callbacks in the process, not just this one, so
	 * it only needs running once per empty queue rather than once per pollEvent call: an app with
	 * several windows draining one queue after another wouldn't otherwise get a consistent snapshot
	 * of events across all of them for the frame. */
	if (eventQueue.empty()) {
		glfwPollEvents();
	}

	if (eventQueue.empty()) {
		return std::nullopt;
	}

	Event event = eventQueue.front();
	eventQueue.pop();
	return event;
}

void RenderWindow::bindDefaultShader(const BlendMode& blendMode) {
	/* setMat4 binds the shader itself (see the note on Shader's setters in Shader.hpp), so an
	 * explicit bind() here would just be a redundant glUseProgram. */
	shader->setMat4(VIEW_PROJECTION_UNIFORM, activeRenderView->getViewProjectionMatrix());
	shader->setFloat("u_PremultiplyTexels", blendMode.premultiplyTexels ? 1.0f : 0.0f);
}

void RenderWindow::bindCustomShader(const std::shared_ptr<Shader>& customShader,
		const std::shared_ptr<Texture2D>& texture, const BlendMode& blendMode) {
	const std::shared_ptr<Texture2D>& boundTexture = (texture && texture->isValid()) ? texture : whiteTexture;
	boundTexture->bind(0);

	customShader->bind();
	customShader->setMat4(VIEW_PROJECTION_UNIFORM, activeRenderView->getViewProjectionMatrix());
	customShader->setInt("u_Texture", 0);

	/* Only a shader that declares it (the Canvas pattern shader) is told: probing first keeps a user
	 * shader that has no use for the flag from logging a missing-uniform line on every draw. */
	if (customShader->hasUniform("u_PremultiplyTexels")) {
		customShader->setFloat("u_PremultiplyTexels", blendMode.premultiplyTexels ? 1.0f : 0.0f);
	}
}

void RenderWindow::bindRenderTarget(uint32_t framebufferId, int width, int height, const View* view) {
	/* Flushes into whatever framebuffer/view were active before the switch -- must run before the
	 * rebind below, otherwise pending quads meant for the old target would be drawn into the new
	 * one once flushed. */
	flushQuadBatch();

	glBindFramebuffer(GL_FRAMEBUFFER, framebufferId);

	applyView(*view, width, height);

	/* scissorRect's Y-flip depends on the active target's height, so it must be redone here whenever
	 * the target changes -- e.g. window vs. a RenderTexture of a different size. Width has no such
	 * flip to redo, but readPixels/writePixels clamp against both, so it's kept in step the same way. */
	activeRenderTargetWidth = width;
	activeRenderTargetHeight = height;
	applyScissor();

	/* The exact-shape clip, unlike the scissor, does not carry across targets: its mask lives in one
	 * framebuffer's stencil buffer. Testing another target against it would compare against that
	 * target's own stencil contents -- never cleared by a pass that only calls setRenderTarget, e.g.
	 * every PostProcessChain ping-pong target -- and blank the image. Suspended here, resumed when
	 * the target it was built on is bound again (glStencilFunc/glStencilOp are left as
	 * endClipMaskBuild set them, since nothing else in the engine touches them). */
	activeFramebufferId = framebufferId;
	if (clipMaskFramebuffer == framebufferId) {
		glEnable(GL_STENCIL_TEST);
	} else {
		glDisable(GL_STENCIL_TEST);
	}
}

void RenderWindow::applyView(const View& view, int width, int height) {
	Vec2 viewportPosition;
	Vec2 viewportSize;
	resolveViewportPixels(view, width, height, viewportPosition, viewportSize);

	/* `resolveViewportPixels` returns a top-left-origin, Y-down position (gl2d convention), but
	 * `glViewport` takes a bottom-left-origin position -- flip Y to convert between the two. */
	/* Each edge is rounded on its own rather than truncating a position and a size: with a fractional
	 * viewport (split-screen at an odd window size) two adjacent views then share the exact same edge,
	 * where truncating left up to a pixel of gap or overlap between them. */
	int viewportLeft = static_cast<int>(std::lround(viewportPosition.x));
	int viewportRight = static_cast<int>(std::lround(viewportPosition.x + viewportSize.x));
	int viewportTop = static_cast<int>(std::lround(viewportPosition.y));
	int viewportBottom = static_cast<int>(std::lround(viewportPosition.y + viewportSize.y));
	glViewport(viewportLeft, height - viewportBottom, viewportRight - viewportLeft,
			viewportBottom - viewportTop);
	activeRenderView = &view;
	updateCullBounds(view);
}

RenderWindow::ClipSurface RenderWindow::getActiveSurface() const {
	return ClipSurface{activeFramebufferId, activeRenderTargetWidth, activeRenderTargetHeight};
}

const View& RenderWindow::getActiveView() const {
	return *activeRenderView;
}

uint64_t RenderWindow::getClearCount() const {
	return clearCount;
}

void RenderWindow::buildClipMask(const ClipSurface& surface, const std::vector<ClipLayer>& layers) {
	if (!isValid()) {
		return;
	}

	makeContextCurrent();

	const ClipSurface previous = getActiveSurface();
	const View* previousView = activeRenderView;
	if (!layers.empty()) {
		if (surface.framebuffer != 0 && glIsFramebuffer(surface.framebuffer) != GL_TRUE) {
			return;
		}
		bindRenderTarget(surface.framebuffer, surface.width, surface.height, previousView);
	}

	beginClipMaskBuild();
	for (std::size_t i = 0; i < layers.size(); ++i) {
		applyView(*layers[i].view, surface.width, surface.height);
		addClipMaskLayer(*layers[i].transform, layers[i].vertices, layers[i].count, static_cast<int>(i));
	}
	endClipMaskBuild(static_cast<int>(layers.size()));

	bindRenderTarget(previous.framebuffer, previous.width, previous.height, previousView);
}

void RenderWindow::updateCullBounds(const View& view) {
	Vec2 size = view.getSize();
	if (size.x == 0.0f || size.y == 0.0f) {
		cullBoundsMin = Vec2(-std::numeric_limits<float>::infinity(), -std::numeric_limits<float>::infinity());
		cullBoundsMax = Vec2(std::numeric_limits<float>::infinity(), std::numeric_limits<float>::infinity());
		return;
	}

	Vec2 halfSize = size * 0.5f;
	Vec2 center = view.getCenter();
	float cosR = std::cos(toRadians(view.getRotation()));
	float sinR = std::sin(toRadians(view.getRotation()));

	const Vec2 localCorners[4] = {
		Vec2(-halfSize.x, -halfSize.y), Vec2(halfSize.x, -halfSize.y),
		Vec2(halfSize.x, halfSize.y), Vec2(-halfSize.x, halfSize.y),
	};

	Vec2 minPoint(std::numeric_limits<float>::max(), std::numeric_limits<float>::max());
	Vec2 maxPoint(std::numeric_limits<float>::lowest(), std::numeric_limits<float>::lowest());
	for (const Vec2& corner : localCorners) {
		Vec2 world = Vec2(corner.x * cosR - corner.y * sinR, corner.x * sinR + corner.y * cosR) + center;
		minPoint.x = std::min(minPoint.x, world.x);
		minPoint.y = std::min(minPoint.y, world.y);
		maxPoint.x = std::max(maxPoint.x, world.x);
		maxPoint.y = std::max(maxPoint.y, world.y);
	}

	cullBoundsMin = minPoint;
	cullBoundsMax = maxPoint;
}

void RenderWindow::applyBlendMode(const BlendMode& blendMode) {
	glBlendFuncSeparate(
			toGlBlendFactor(blendMode.colorSrcFactor), toGlBlendFactor(blendMode.colorDstFactor),
			toGlBlendFactor(blendMode.alphaSrcFactor), toGlBlendFactor(blendMode.alphaDstFactor));
	glBlendEquationSeparate(
			toGlBlendEquation(blendMode.colorEquation), toGlBlendEquation(blendMode.alphaEquation));
}

void RenderWindow::startQuadBatch() {
	quadVertexCount = 0;
	quadIndexCount = 0;

	/* Slot 0 keeps the white texture; the others are released so a finished batch stops keeping user
	 * textures alive until some later batch happens to overwrite its slot. */
	for (uint32_t i = 1; i < MAX_TEXTURE_SLOTS; ++i) {
		textureSlots[i].reset();
	}
	textureSlotIndex = 1;

	/* Same reasoning for a custom-shader batch's shader and its single texture; a new batch starts as
	 * a default-shader one until a quad says otherwise. */
	currentBatchShader.reset();
	currentBatchTexture.reset();
}

void RenderWindow::flushQuadBatch() {
	if (quadIndexCount == 0) {
		return;
	}

	/* Bound here rather than assumed from clear(): drawing into a window without clearing it first,
	 * or after user code bound a program of its own, would otherwise draw with whatever program is
	 * current and a u_ViewProjection still at its zero-initialized value -- every vertex collapses to
	 * w = 0 and nothing rasterizes, silently. */
	if (currentBatchShader) {
		bindCustomShader(currentBatchShader, currentBatchTexture, currentBatchBlendMode);
	} else {
		bindDefaultShader(currentBatchBlendMode);
	}
	applyBlendMode(currentBatchBlendMode);

	uint32_t dataSize = static_cast<uint32_t>(quadVertexCount * sizeof(Vertex2D));
	quadVertexBuffer->setData(quadVertexBufferBase.data(), dataSize);

	/* Only the default shader reads the slot array: a custom fragment stage samples u_Texture on
	 * unit 0, where bindCustomShader has just bound the batch's single texture. */
	if (!currentBatchShader) {
		for (uint32_t i = 0; i < textureSlotIndex; ++i) {
			textureSlots[i]->bind(i);
		}
	}

	quadVertexArray->bind();
	glDrawElements(GL_TRIANGLES, static_cast<int>(quadIndexCount), GL_UNSIGNED_INT, nullptr);

	startQuadBatch();
}

void RenderWindow::flushCustomShaderBatch() {
	if (currentBatchShader) {
		flushQuadBatch();
	}
}

void RenderWindow::nextQuadBatchIfFull(const std::shared_ptr<Texture2D>& texture, const BlendMode& blendMode,
		const std::shared_ptr<Shader>& customShader) {
	/* One batch is one draw call, so it can only carry one shader: an incoming quad drawn with
	 * another one ends it, exactly as a differing blend mode does. A custom-shader batch also carries
	 * a single texture rather than MAX_TEXTURE_SLOTS -- its fragment stage samples u_Texture on unit
	 * 0 (the contract in RenderStates) and never reads the slot array -- so a different texture ends
	 * it too. For the default shader the slot test stands: only a texture that isn't bound in this
	 * batch yet needs a free slot, an untextured quad or one reusing a texture already present fits
	 * even when every slot is taken. An empty batch (quadIndexCount == 0) never counts as a mismatch:
	 * it has no shader, texture or blend mode of its own yet, it is about to adopt the incoming ones
	 * below. */
	const Shader* batchShader = (customShader && customShader->isValid()) ? customShader.get() : nullptr;
	bool started = quadIndexCount > 0;

	bool needsNewSlot = !batchShader && texture && texture->isValid() && findTextureSlot(*texture) < 0;
	bool shaderChanged = started && batchShader != currentBatchShader.get();
	bool textureChanged = started && batchShader && texture.get() != currentBatchTexture.get();
	bool blendModeChanged = started && blendMode != currentBatchBlendMode;

	if (quadIndexCount >= maxIndices || (needsNewSlot && textureSlotIndex >= MAX_TEXTURE_SLOTS)
			|| shaderChanged || textureChanged || blendModeChanged) {
		flushQuadBatch();
	}

	if (quadIndexCount == 0) {
		currentBatchBlendMode = blendMode;

		if (batchShader) {
			currentBatchShader = customShader;
			currentBatchTexture = texture;
		}
	}
}

int RenderWindow::findTextureSlot(const Texture2D& texture) const {
	for (uint32_t i = 1; i < textureSlotIndex; ++i) {
		if (*textureSlots[i] == texture) {
			return static_cast<int>(i);
		}
	}

	return -1;
}

float RenderWindow::resolveTextureSlot(const std::shared_ptr<Texture2D>& texture) {
	/* Slot 0 holds the 1x1 white texture. A texture that failed to load goes there too: binding its
	 * id 0 would sample the incomplete default texture object, and each failed load would eat a slot
	 * of its own. */
	if (!texture || !texture->isValid()) {
		return 0.0f;
	}

	int existingSlot = findTextureSlot(*texture);
	if (existingSlot >= 0) {
		return static_cast<float>(existingSlot);
	}

	/* Invariant held by the caller, not by this function: drawQuad always runs nextQuadBatchIfFull
	 * with the same texture first, which flushes when a new texture would need a slot and none is
	 * left. Any other caller must do the same, or overflow textureSlots. */
	assert(textureSlotIndex < MAX_TEXTURE_SLOTS);

	float index = static_cast<float>(textureSlotIndex);
	textureSlots[textureSlotIndex] = texture;
	++textureSlotIndex;
	return index;
}

/**
 * @brief Mirrors a quad's Y texture coordinates if its texture stores pixels bottom-to-top.
 *
 * @param texture Texture the quad samples from; a null or invalid texture is left alone.
 * @param texCoordMin Top-left texture coordinate, its Y replaced by `1 - y` if flipped.
 * @param texCoordMax Bottom-right texture coordinate, its Y replaced by `1 - y` if flipped.
 */
static void applyPixelsFlippedTexCoords(const std::shared_ptr<Texture2D>& texture, Vec2& texCoordMin,
		Vec2& texCoordMax) {
	if (texture && texture->isValid() && texture->arePixelsFlipped()) {
		/* Not a swap of the two: that only mirrors the full texture, and picks the opposite half of it
		 * for a source rectangle. */
		texCoordMin.y = 1.0f - texCoordMin.y;
		texCoordMax.y = 1.0f - texCoordMax.y;
	}
}

/**
 * @brief Transforms a quad's four local corners into world space.
 *
 * The one place the corner order is defined -- `(0, 0)`, `(size.x, 0)`, `size`, `(0, size.y)` --
 * so the cull test, the batched path and the immediate path cannot disagree about which four points
 * a quad is made of. `drawQuad` transforms them once here and hands the same four to both
 * `isBoundsVisible` and `buildQuadVertices`: those corners *are* the quad's geometry, so the cull
 * test reuses work the draw had to do anyway instead of doubling it on every visible quad.
 *
 * `drawCircle` reuses it too -- a circle's local bounding square is `(0, 0)` to `(2 * radius,
 * 2 * radius)`, which is exactly a quad of that size.
 *
 * `transformBoundsCorners` is the same construction over an arbitrary local box, for a shape whose
 * geometry does not start at the local origin -- what the public `isVisible` hands to callers.
 *
 * @param transform Local-to-world transform.
 * @param size Local width and height of the quad.
 * @param corners Destination for the four transformed corners, in the order above.
 */
static void transformBoundsCorners(const Mat4& transform, const Vec2& localMin, const Vec2& localMax,
		Vec3 (&corners)[4]) {
	corners[0] = transformPoint2D(transform, localMin.x, localMin.y);
	corners[1] = transformPoint2D(transform, localMax.x, localMin.y);
	corners[2] = transformPoint2D(transform, localMax.x, localMax.y);
	corners[3] = transformPoint2D(transform, localMin.x, localMax.y);
}

static void transformQuadCorners(const Mat4& transform, const Vec2& size, Vec3 (&corners)[4]) {
	transformBoundsCorners(transform, Vec2(0.0f, 0.0f), size, corners);
}

void RenderWindow::buildQuadVertices(const Vec3 (&corners)[4], const Color& color, float textureIndex,
		const Vec2& texCoordMin, const Vec2& texCoordMax, Vertex2D* vertices) {
	const Vec2 texCoords[4] = {
		Vec2(texCoordMin.x, texCoordMin.y),
		Vec2(texCoordMax.x, texCoordMin.y),
		Vec2(texCoordMax.x, texCoordMax.y),
		Vec2(texCoordMin.x, texCoordMax.y),
	};

	for (int i = 0; i < 4; ++i) {
		vertices[i].position = corners[i];
		writeVertexColor(vertices[i].color, color);
		vertices[i].texCoord = texCoords[i];
		vertices[i].texIndex = textureIndex;
	}
}

bool RenderWindow::isBoundsVisible(const Vec3 (&corners)[4]) const {
	float minX = corners[0].x;
	float maxX = corners[0].x;
	float minY = corners[0].y;
	float maxY = corners[0].y;
	for (int i = 1; i < 4; ++i) {
		minX = std::min(minX, corners[i].x);
		maxX = std::max(maxX, corners[i].x);
		minY = std::min(minY, corners[i].y);
		maxY = std::max(maxY, corners[i].y);
	}

	return isWorldBoxVisible(minX, maxX, minY, maxY);
}

bool RenderWindow::isWorldBoxVisible(float minX, float maxX, float minY, float maxY) const {
	return maxX >= cullBoundsMin.x && minX <= cullBoundsMax.x
			&& maxY >= cullBoundsMin.y && minY <= cullBoundsMax.y;
}

bool RenderWindow::isVisible(const Mat4& transform, const Vec2& localMin, const Vec2& localMax) const {
	Vec3 corners[4];
	transformBoundsCorners(transform, localMin, localMax, corners);
	return isBoundsVisible(corners);
}

void RenderWindow::drawQuadImmediate(const Mat4& transform, const Vec2& size, const Color& color,
		const std::shared_ptr<Texture2D>& texture, const std::shared_ptr<Shader>& customShader,
		const BlendMode& blendMode, const Vec2& texCoordMin, const Vec2& texCoordMax) {
	/* Flushed first so pending default-shader quads still render under the previous draw order,
	 * the same reasoning drawCircle uses to flush before its own immediate draw. */
	flushQuadBatch();

	Vec2 flippedTexCoordMin = texCoordMin;
	Vec2 flippedTexCoordMax = texCoordMax;
	applyPixelsFlippedTexCoords(texture, flippedTexCoordMin, flippedTexCoordMax);

	Vec3 corners[4];
	transformQuadCorners(transform, size, corners);

	/* Slot 0 is unused by a custom fragment stage, which samples u_Texture directly. */
	Vertex2D vertices[4];
	buildQuadVertices(corners, color, 0.0f, flippedTexCoordMin, flippedTexCoordMax, vertices);

	immediateQuadVertexBuffer->setData(vertices, static_cast<uint32_t>(sizeof(vertices)));

	bindCustomShader(customShader, texture, blendMode);
	applyBlendMode(blendMode);

	immediateQuadVertexArray->bind();
	glDrawElements(GL_TRIANGLES, 6, GL_UNSIGNED_INT, nullptr);
}

void RenderWindow::drawQuad(const Mat4& transform, const Vec2& size, const Color& color,
		const std::shared_ptr<Texture2D>& texture, const std::shared_ptr<Shader>& customShader,
		const BlendMode& blendMode, const Vec2& texCoordMin, const Vec2& texCoordMax) {
	if (!isValid()) {
		return;
	}

	makeContextCurrent();

	bool hasCustomShader = customShader && customShader->isValid();

	/* A custom-shader quad only joins the batch when it comes from a Drawable's draw(): the batch
	 * defers its draw call, and a custom shader draws with whatever uniforms are current when that
	 * finally happens -- draw() is what bounds the deferral to the single drawable that could have
	 * set them. A direct caller has no such bracket, so it keeps the immediate path and its draw call
	 * is issued before drawQuad returns: ShaderEffect relies on exactly that, binding its extra input
	 * textures on units 1+ right before submitting its full-screen quad. */
	if (hasCustomShader && !insideDrawableDraw) {
		drawQuadImmediate(transform, size, color, texture, customShader, blendMode, texCoordMin,
				texCoordMax);
		return;
	}

	/* Transformed once here and reused by buildQuadVertices below, so a quad that survives the test
	 * pays for its corners exactly once -- the cull test then costs only the min/max over four
	 * points it already has. */
	Vec3 corners[4];
	transformQuadCorners(transform, size, corners);

	/* Tested before any batch/texture-slot bookkeeping: a quad entirely outside the active view
	 * contributes no pixels either way, so skipping it here is indistinguishable from submitting it
	 * and letting it rasterize to nothing -- draw order is unaffected. Skipped for a custom shader,
	 * whose vertex stage may move the geometry anywhere these corners no longer describe. */
	if (!hasCustomShader && !isBoundsVisible(corners)) {
		return;
	}

	nextQuadBatchIfFull(texture, blendMode, customShader);

	/* A custom fragment stage samples u_Texture on unit 0 rather than the slot array, so it spends no
	 * slot: the batch binds its one texture there itself, at flush time. */
	float textureIndex = hasCustomShader ? 0.0f : resolveTextureSlot(texture);

	Vec2 flippedTexCoordMin = texCoordMin;
	Vec2 flippedTexCoordMax = texCoordMax;
	applyPixelsFlippedTexCoords(texture, flippedTexCoordMin, flippedTexCoordMax);

	buildQuadVertices(corners, color, textureIndex, flippedTexCoordMin, flippedTexCoordMax,
			&quadVertexBufferBase[quadVertexCount]);

	quadVertexCount += 4;
	quadIndexCount += 6;
}

void RenderWindow::drawPass(const Vec2& size, const std::shared_ptr<Texture2D>& texture,
		const std::shared_ptr<Shader>& shader) {
	if (!isValid() || !shader || !shader->isValid()) {
		return;
	}

	makeContextCurrent();
	drawQuadImmediate(Mat4::identity(), size, Color::WHITE, texture, shader, BlendMode::NONE,
			Vec2(0.0f, 0.0f), Vec2(1.0f, 1.0f));
}

void RenderWindow::drawCircle(const Mat4& transform, float radius, uint32_t pointCount, const Color& color,
		const std::shared_ptr<Shader>& customShader, const BlendMode& blendMode) {
	if (!isValid()) {
		return;
	}

	makeContextCurrent();

	uint32_t clampedPointCount = std::min(pointCount, MAX_CIRCLE_POINTS);
	if (clampedPointCount < 3) {
		return;
	}

	bool hasCustomShader = customShader && customShader->isValid();

	/* Same reasoning as drawQuad's cull test: the circle's local bounding square is (0, 0) to
	 * (2 * radius, 2 * radius), matching its (radius, radius) local center, so the quad corner
	 * helper yields exactly the four points to test. Nothing downstream reuses them -- the fan is
	 * built from its own rim points -- so unlike drawQuad this really is four extra transforms, paid
	 * once per circle against a whole immediate draw call. Skipped for a custom shader, exactly as
	 * drawQuad skips it by taking its immediate path before testing: a user vertex stage may move
	 * the geometry anywhere, so a CPU-side bounding box is no longer a bound on what the draw
	 * actually covers. */
	if (!hasCustomShader) {
		Vec3 boundsCorners[4];
		transformQuadCorners(transform, Vec2(radius * 2.0f, radius * 2.0f), boundsCorners);
		if (!isBoundsVisible(boundsCorners)) {
			return;
		}
	}

	/* Drawn immediately (not batched with quads) so that draw order is preserved when a circle is
	 * submitted in between two quads. */
	flushQuadBatch();

	Vec2 center(radius, radius);

	/* Reused, not rebuilt: its capacity was reserved once in initRenderer. */
	circleVertices.clear();

	Vertex2D centerVertex;
	centerVertex.position = transformPoint2D(transform, center.x, center.y);
	writeVertexColor(centerVertex.color, color);
	centerVertex.texCoord = Vec2(0.5f, 0.5f);
	centerVertex.texIndex = 0.0f;
	circleVertices.push_back(centerVertex);

	for (uint32_t i = 0; i <= clampedPointCount; ++i) {
		float angle = (static_cast<float>(i % clampedPointCount) / static_cast<float>(clampedPointCount))
				* 2.0f * PI;
		Vec2 localPoint = center + Vec2(std::cos(angle), std::sin(angle)) * radius;

		Vertex2D rimVertex;
		rimVertex.position = transformPoint2D(transform, localPoint.x, localPoint.y);
		writeVertexColor(rimVertex.color, color);
		rimVertex.texCoord = Vec2(0.5f, 0.5f);
		rimVertex.texIndex = 0.0f;
		circleVertices.push_back(rimVertex);
	}

	circleVertexBuffer->setData(circleVertices.data(),
			static_cast<uint32_t>(circleVertices.size() * sizeof(Vertex2D)));
	circleVertexArray->bind();

	if (hasCustomShader) {
		bindCustomShader(customShader, nullptr, blendMode);
	} else {
		bindDefaultShader(blendMode);
		whiteTexture->bind(0);
	}
	applyBlendMode(blendMode);

	glDrawArrays(GL_TRIANGLE_FAN, 0, static_cast<int>(circleVertices.size()));
}

namespace {

/** @brief How many consecutive oversized calls a scratch buffer must see before it is reclaimed --
 * long enough that a buffer sized for a one-off spike (a burst of extra `PrimitiveArray` frames)
 * isn't immediately shrunk and regrown on the very next call that needs it again. */
constexpr uint32_t SCRATCH_SHRINK_THRESHOLD_FRAMES = 120;

/** @brief How much bigger than the current need a scratch buffer's capacity must be to count as
 * oversized. */
constexpr std::size_t SCRATCH_SHRINK_FACTOR = 4;

} /* namespace */

void RenderWindow::shrinkScratchIfOversized(std::vector<Vertex2D>& scratch,
		uint32_t& consecutiveOversizedFrames, std::size_t neededCount) {
	if (scratch.capacity() > SCRATCH_SHRINK_FACTOR * neededCount) {
		++consecutiveOversizedFrames;
		if (consecutiveOversizedFrames >= SCRATCH_SHRINK_THRESHOLD_FRAMES) {
			scratch.shrink_to_fit();
			consecutiveOversizedFrames = 0;
		}
	} else {
		consecutiveOversizedFrames = 0;
	}
}

void RenderWindow::ensurePrimitiveCapacity(uint32_t vertexCount) {
	if (vertexCount <= primitiveVertexCapacity) {
		return;
	}

	/* Geometric growth amortizes the cost across calls: a PrimitiveArray that grows by a vertex or
	 * two per frame (a trail, a lengthening curve -- exactly this class's use case) would otherwise
	 * destroy and recreate its VAO/VBO every single frame. */
	uint32_t newCapacity = std::max(vertexCount, primitiveVertexCapacity * 2);

	primitiveVertexArray = std::make_shared<VertexArray>();
	primitiveVertexBuffer = std::make_shared<VertexBuffer>(
			static_cast<uint32_t>(newCapacity * sizeof(Vertex2D)));
	primitiveVertexBuffer->setLayout(vertex2DLayout());
	primitiveVertexArray->addVertexBuffer(primitiveVertexBuffer);
	primitiveVertexCapacity = newCapacity;
}

void RenderWindow::ensureCacheCapacity(PrimitiveCache& cache, uint32_t vertexCount) {
	if (vertexCount <= cache.vertexCapacity) {
		return;
	}

	/* Same geometric-growth reasoning as ensurePrimitiveCapacity: a cache still rebuilds every frame
	 * for the shrinking/growing-trail case its dirty flag can't avoid a re-upload for anyway, so
	 * amortizing the VAO/VBO churn matters there just as much as it does for the shared scratch
	 * buffer. */
	uint32_t newCapacity = std::max(vertexCount, cache.vertexCapacity * 2);

	cache.vertexArray = std::make_shared<VertexArray>();
	cache.vertexBuffer = std::make_shared<VertexBuffer>(static_cast<uint32_t>(newCapacity * sizeof(Vertex2D)));
	cache.vertexBuffer->setLayout(vertex2DLayout());
	cache.vertexArray->addVertexBuffer(cache.vertexBuffer);
	cache.vertexCapacity = newCapacity;
}

/**
 * @brief Picks the texture coordinate a `drawPrimitives` vertex uploads: zero when no texture is
 * sampled, and Y-mirrored (`1 - y`) for a texture whose pixels are stored upside down.
 *
 * The per-vertex counterpart of `applyPixelsFlippedTexCoords`, which only has a quad's two corners
 * to mirror. `1 - y` also holds under `Repeat` wrapping, where it samples the same
 * mirrored row. Without it, a `RenderTexture`-backed `CanvasPattern` came out upside down as soon
 * as `Canvas` routed it here (any antialiased quad, every `fill`/`stroke`) rather than through
 * `drawQuad`.
 *
 * @param texCoord The caller's texture coordinate.
 * @param keepsTexCoords Whether the draw reads texture coordinates at all: a texture is sampled, or
 * a custom shader may use them.
 * @param pixelsFlipped Whether the bound texture reports `Texture2D::arePixelsFlipped`.
 * @return The texture coordinate to write into the vertex.
 */
static Vec2 primitiveTexCoord(const Vec2& texCoord, bool keepsTexCoords, bool pixelsFlipped) {
	if (!keepsTexCoords) {
		return Vec2(0.0f, 0.0f);
	}

	return pixelsFlipped ? Vec2(texCoord.x, 1.0f - texCoord.y) : texCoord;
}

void RenderWindow::drawPrimitives(const Mat4& transform, const Vertex* vertices, std::size_t count,
		PrimitiveType type, const std::shared_ptr<Shader>& customShader, const BlendMode& blendMode,
		const std::shared_ptr<Texture2D>& texture) {
	if (!isValid() || count == 0) {
		return;
	}

	makeContextCurrent();

	bool hasCustomShader = customShader && customShader->isValid();
	bool hasTexture = texture && texture->isValid();
	bool pixelsFlipped = hasTexture && texture->arePixelsFlipped();

	/* A custom fragment stage may read v_TexCoord for its own purposes (a UV gradient) even with no
	 * texture bound, so its coordinates always pass through; only the default shader's would be
	 * meaningless without one. */
	bool keepsTexCoords = hasTexture || hasCustomShader;

	/* Unlike a quad or a circle, a raw primitive's bounds don't follow from its arguments -- they
	 * only fall out of a pass over the vertices. Rather than pay for a separate pass, the
	 * world-space box is accumulated inside the transform loop this call has to run anyway, which
	 * puts the cull test *after* it. */
	primitiveVerticesBase.resize(count);
	shrinkScratchIfOversized(primitiveVerticesBase, primitiveVerticesOversizedFrames, count);
	float minX = std::numeric_limits<float>::max();
	float maxX = std::numeric_limits<float>::lowest();
	float minY = std::numeric_limits<float>::max();
	float maxY = std::numeric_limits<float>::lowest();
	for (std::size_t i = 0; i < count; ++i) {
		Vertex2D& vertex = primitiveVerticesBase[i];
		vertex.position = transformPoint2D(transform, vertices[i].position.x, vertices[i].position.y);
		writeVertexColor(vertex.color, vertices[i].color);
		vertex.texCoord = primitiveTexCoord(vertices[i].texCoord, keepsTexCoords, pixelsFlipped);
		vertex.texIndex = 0.0f;

		minX = std::min(minX, vertex.position.x);
		maxX = std::max(maxX, vertex.position.x);
		minY = std::min(minY, vertex.position.y);
		maxY = std::max(maxY, vertex.position.y);
	}

	/* Skipped for a custom shader for the same reason drawQuad/drawCircle skip theirs: a user vertex
	 * stage may move the geometry anywhere these transformed positions don't describe. */
	float cullMargin = pixelsToWorld(PRIMITIVE_CULL_MARGIN_PIXELS);
	if (!hasCustomShader && !isWorldBoxVisible(minX - cullMargin, maxX + cullMargin, minY - cullMargin,
			maxY + cullMargin)) {
		return;
	}

	ensurePrimitiveCapacity(static_cast<uint32_t>(count));

	/* Drawn immediately (not batched with quads), for the same reason as drawCircle: preserves draw
	 * order when this is submitted in between two quads. Flushed only once this call is certain to
	 * draw, which is late but still before its own draw call -- all draw order asks for. Everything
	 * above is pure CPU work into primitiveVerticesBase, so a primitive that culls out leaves the
	 * pending batch whole instead of splitting it (and releasing its texture slots) for a draw that
	 * never happens. */
	flushQuadBatch();

	primitiveVertexBuffer->setData(primitiveVerticesBase.data(),
			static_cast<uint32_t>(count * sizeof(Vertex2D)));
	primitiveVertexArray->bind();

	if (hasCustomShader) {
		bindCustomShader(customShader, texture, blendMode);
	} else {
		bindDefaultShader(blendMode);
		if (hasTexture) {
			texture->bind(0);
		} else {
			whiteTexture->bind(0);
		}
	}
	applyBlendMode(blendMode);

	glDrawArrays(toGlPrimitiveType(type), 0, static_cast<int>(count));
}

void RenderWindow::drawTrianglesSingleCoverage(const Mat4& transform, const Vertex* vertices,
		std::size_t count, const BlendMode& blendMode, const std::shared_ptr<Texture2D>& texture,
		const std::shared_ptr<Shader>& customShader) {
	if (!isValid() || count == 0) {
		return;
	}

	makeContextCurrent();

	/* Every pixel inside the active clip (if any) holds exactly clipDepth in this target's stencil
	 * buffer, and every pixel of a target with no clip holds 0 -- clear() zeroes it, and nothing but
	 * the clip writes it. The clip mask only exists on the framebuffer it was built on. */
	int clipDepth = (clipMaskFramebuffer == activeFramebufferId) ? clipMaskDepth : 0;

	/* Pass 1, with color: a pixel at clipDepth takes the first triangle that covers it and is raised
	 * to clipDepth + 1, which every later triangle then fails against. The pending quad batch is
	 * flushed by drawPrimitives *before* it draws, but the stencil state is set up here first -- so
	 * flush now, or the batch would be drawn under this call's stencil rules. */
	flushQuadBatch();

	glEnable(GL_STENCIL_TEST);
	glStencilMask(0xFF);
	glStencilFunc(GL_EQUAL, clipDepth, 0xFF);
	glStencilOp(GL_KEEP, GL_KEEP, GL_INCR);
	drawPrimitives(transform, vertices, count, PrimitiveType::Triangles, customShader, blendMode,
			texture);

	/* Pass 2, colorless: the same triangles walk the raised pixels back down, again once each (the
	 * first to reach a pixel decrements it, the rest see clipDepth and fail), leaving the stencil
	 * buffer as it was found. */
	glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
	glStencilFunc(GL_EQUAL, clipDepth + 1, 0xFF);
	glStencilOp(GL_KEEP, GL_KEEP, GL_DECR);
	drawPrimitives(transform, vertices, count, PrimitiveType::Triangles, customShader, BlendMode::NONE,
			texture);
	glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);

	/* Back to the state endClipMaskBuild/bindRenderTarget leave: the clip test if one is active on
	 * this target, no stencil test otherwise; writes off either way. */
	glStencilMask(0x00);
	glStencilOp(GL_KEEP, GL_KEEP, GL_KEEP);
	if (clipDepth > 0) {
		glStencilFunc(GL_LEQUAL, clipDepth, 0xFF);
	} else {
		glDisable(GL_STENCIL_TEST);
	}
}

/**
 * @brief Compares two matrices element-wise, for `drawPrimitives(PrimitiveCache&, ...)` to tell
 * whether a cache's last-uploaded transform still matches the one it is being drawn with.
 */
static bool transformsEqual(const Mat4& a, const Mat4& b) {
	const float* dataA = a.getData();
	const float* dataB = b.getData();
	for (int i = 0; i < 16; ++i) {
		if (dataA[i] != dataB[i]) {
			return false;
		}
	}

	return true;
}

void RenderWindow::drawPrimitives(PrimitiveCache& cache, bool verticesChanged, const Mat4& transform,
		const Vertex* vertices, std::size_t count, PrimitiveType type,
		const std::shared_ptr<Shader>& customShader, const BlendMode& blendMode,
		const std::shared_ptr<Texture2D>& texture) {
	if (!isValid() || count == 0) {
		return;
	}

	makeContextCurrent();

	bool hasCustomShader = customShader && customShader->isValid();
	bool hasTexture = texture && texture->isValid();
	bool pixelsFlipped = hasTexture && texture->arePixelsFlipped();

	/* VAOs are per-context: a cache last drawn in another window must start over in this one. */
	claimPrimitiveCache(cache);

	/* Same reasoning as the uncached overload: a custom shader always gets its coordinates. */
	bool keepsTexCoords = hasTexture || hasCustomShader;

	/* Rebuilds exactly when something the cached data depends on changed: the caller-reported dirty
	 * flag, the vertex count, whether a texture is now sampled or is Y-flipped (either changes what
	 * texCoord holds), or the transform. Comparing the transform by value (transformsEqual) is 16 float comparisons --
	 * negligible next to the per-vertex transform loop it lets this skip. */
	bool needsRebuild = !cache.hasData || verticesChanged || count != cache.lastVertexCount
			|| keepsTexCoords != cache.lastHasTexture || pixelsFlipped != cache.lastPixelsFlipped
			|| !transformsEqual(transform, cache.lastTransform);

	if (needsRebuild) {
		/* Shared scratch rather than a buffer owned by the cache: this copy only needs to survive
		 * the span between building it below and uploading it a few lines down, so every
		 * PrimitiveCache paying for a permanent CPU-side duplicate of its own GPU data would be pure
		 * waste. A typed vector also removes the reinterpret_cast the old byte-buffer version needed
		 * to view its storage as Vertex2D. */
		cacheVerticesScratch.resize(count);
		shrinkScratchIfOversized(cacheVerticesScratch, cacheVerticesOversizedFrames, count);

		float minX = std::numeric_limits<float>::max();
		float maxX = std::numeric_limits<float>::lowest();
		float minY = std::numeric_limits<float>::max();
		float maxY = std::numeric_limits<float>::lowest();
		for (std::size_t i = 0; i < count; ++i) {
			Vertex2D& vertex = cacheVerticesScratch[i];
			vertex.position = transformPoint2D(transform, vertices[i].position.x, vertices[i].position.y);
			writeVertexColor(vertex.color, vertices[i].color);
			vertex.texCoord = primitiveTexCoord(vertices[i].texCoord, keepsTexCoords, pixelsFlipped);
			vertex.texIndex = 0.0f;

			minX = std::min(minX, vertex.position.x);
			maxX = std::max(maxX, vertex.position.x);
			minY = std::min(minY, vertex.position.y);
			maxY = std::max(maxY, vertex.position.y);
		}

		ensureCacheCapacity(cache, static_cast<uint32_t>(count));
		cache.vertexBuffer->setData(cacheVerticesScratch.data(),
				static_cast<uint32_t>(count * sizeof(Vertex2D)));

		cache.lastTransform = transform;
		cache.lastVertexCount = count;
		cache.lastHasTexture = keepsTexCoords;
		cache.lastPixelsFlipped = pixelsFlipped;
		cache.hasData = true;
		cache.minX = minX;
		cache.maxX = maxX;
		cache.minY = minY;
		cache.maxY = maxY;
	}

	/* Skipped for a custom shader for the same reason drawQuad/drawCircle skip theirs: a user vertex
	 * stage may move the geometry anywhere these transformed positions don't describe. */
	float cullMargin = pixelsToWorld(PRIMITIVE_CULL_MARGIN_PIXELS);
	if (!hasCustomShader && !isWorldBoxVisible(cache.minX - cullMargin, cache.maxX + cullMargin,
			cache.minY - cullMargin, cache.maxY + cullMargin)) {
		return;
	}

	/* Flushed only once this call is certain to draw, the same reasoning as the uncached overload. */
	flushQuadBatch();

	cache.vertexArray->bind();

	if (hasCustomShader) {
		bindCustomShader(customShader, texture, blendMode);
	} else {
		bindDefaultShader(blendMode);
		if (hasTexture) {
			texture->bind(0);
		} else {
			whiteTexture->bind(0);
		}
	}
	applyBlendMode(blendMode);

	glDrawArrays(toGlPrimitiveType(type), 0, static_cast<int>(count));
}

const char* RenderWindow::getDefaultVertexSource() {
	return QUAD_VERTEX_SOURCE;
}

bool RenderWindow::isGlfwInitialized() {
	return glfwInitialized;
}

} /* namespace gl2d */
