#include "gl2d/Gl2d.hpp"
#include "imgui.h"
#include <glad/gl.h>
#include <cstdio>
#include <cstdlib>

/* Written while reviewing the Dear ImGui integration (see ../integrate-imgui.md).
 *
 * ImGuiLayer::render() reaches the right OpenGL context by accident: RenderWindow::setRenderTarget,
 * which it calls for the draw-order invariant, calls makeContextCurrent() itself. Nothing else in
 * the class did -- and ImGui's OpenGL3 backend owns GL objects of its own (a shader, a VAO, the
 * font atlas), created lazily by the first ImGui_ImplOpenGL3_NewFrame and destroyed by
 * ImGui_ImplOpenGL3_Shutdown. RenderWindow passes no share window to glfwCreateWindow, so contexts
 * are not shared: those objects belong to whichever context happened to be current at the time, and
 * the names mean nothing in any other one.
 *
 * Every RenderWindow method that touches GL opens with makeContextCurrent() for exactly this
 * reason; the constructor, newFrame() and ~ImGuiLayer now do too, through a friend declaration on
 * RenderWindow (makeContextCurrent is private).
 *
 * Unreachable with a single window, where the only context is always the current one -- which is
 * why examples/imgui and examples/imguiglow never see it. Reachable as soon as a second RenderWindow
 * exists, since the current context is simply the last one created or drawn into: creating window B
 * after A is enough to aim the constructor at the wrong one, and any ordinary two-window render loop
 * re-aims newFrame() and the destructor the same way. This test sets up all three.
 *
 * Only newFrame()'s call is actually discriminant, and deliberately so -- what the other two guard
 * is real but not observable from a test:
 *   - the constructor's: ImGui_ImplOpenGL3_Init only reads the GL version string, it creates
 *     nothing, so as long as newFrame() re-aims before the device objects are built, a wrong
 *     context here costs nothing today. It is kept because "which context did Init measure" is not
 *     a property this class should depend on the next backend release preserving.
 *   - the destructor's: ImGui_ImplOpenGL3_Shutdown deletes names that belong to A while B is
 *     current. GL ignores a delete of a name it does not know, so the visible result is a leak in A
 *     rather than an error -- and the two contexts hand out names from the same low integers, so
 *     whether it instead deletes an unrelated object of B's is up to the driver. Neither outcome is
 *     something to assert on; both are worth not causing.
 * Verified by removing each of the three in turn: without newFrame()'s the run dies with SIGSEGV
 * (exit 139), without either of the other two it still passes. */

static int fails = 0;
static void check(const char* what, bool ok) {
	std::printf("  %-64s %s\n", what, ok ? "OK" : "FAIL");
	if (!ok) ++fails;
}

/* readPixels takes top-left coordinates and flushes the pending batch itself, so no manual flip or
 * flush here (unlike ClipMaskContextSwitch, which reads through raw glReadPixels). */
static void pixelIs(const char* what, gl2d::RenderWindow& window, int x, int y, int r, int g,
		int b) {
	uint8_t p[4] = {0, 0, 0, 0};
	window.readPixels(gl2d::IntRect(x, y, 1, 1), p);

	/* Tolerant compare: the value travels through ImGui's own vertex colors and blending, so an
	 * exact match is not the point -- which of the two colors won is. */
	bool ok = std::abs(static_cast<int>(p[0]) - r) < 40 && std::abs(static_cast<int>(p[1]) - g) < 40
			&& std::abs(static_cast<int>(p[2]) - b) < 40;
	std::printf("  %-64s %3d %3d %3d (expected %3d %3d %3d) %s\n", what, p[0], p[1], p[2], r, g, b,
			ok ? "OK" : "FAIL");
	if (!ok) ++fails;
}

/* Draws a frame into B, which leaves B's context current -- what any real two-window loop does
 * between two touches of A, and the whole setup this test needs. */
static void drawIntoOtherWindow(gl2d::RenderWindow& other) {
	other.clear(gl2d::Color(0, 0, 64));
	other.display();
}

int main() {
	gl2d::WindowProps propsA("ImGuiContextSwitch A", 200, 200);
	gl2d::RenderWindow windowA(propsA);

	if (!windowA.getNativeWindow()) {
		std::printf("SKIP: no OpenGL context available\n");
		return 77;
	}

	/* Created after A, so B's context -- not A's -- is the one left current for the ImGuiLayer
	 * constructor below. That alone is the constructor half of the bug. */
	gl2d::WindowProps propsB("ImGuiContextSwitch B", 200, 200);
	gl2d::RenderWindow windowB(propsB);
	if (!windowB.getNativeWindow()) {
		std::printf("SKIP: a second OpenGL context is not available\n");
		return 77;
	}

	{
		gl2d::ImGuiLayer ui(windowA);
		check("ImGuiLayer built on A while B's context is current", ui.isValid());

		/* Drain whatever window/context creation left behind, so the checks below measure this run. */
		while (glGetError() != GL_NO_ERROR) {
		}

		std::printf("A frame opened across a context switch still reaches window A:\n");

		/* The newFrame() half: B is current again right before the layer's frame opens, and the
		 * first ImGui_ImplOpenGL3_NewFrame is what actually creates the backend's shader/VAO/font
		 * atlas. Without newFrame()'s makeContextCurrent they are created in B, then used by
		 * render() after setRenderTarget has switched to A -- which does not merely draw nothing,
		 * it takes the process down. */
		drawIntoOtherWindow(windowB);

		ui.newFrame();
		ImGui::GetForegroundDrawList()->AddRectFilled(ImVec2(0.0f, 0.0f), ImVec2(200.0f, 200.0f),
				IM_COL32(0, 255, 0, 255));

		windowA.clear(gl2d::Color::RED);
		ui.render();

		pixelIs("ImGui's UI reaches A's framebuffer, over the red scene", windowA, 100, 100, 0, 255,
				0);
		check("no GL error left by the ImGui pass", glGetError() == GL_NO_ERROR);

		windowA.display();

		/* The destructor half: B is current when the layer goes out of scope just below, so
		 * ImGui_ImplOpenGL3_Shutdown deletes A's GL objects from B. Set up rather than asserted on
		 * (see the header comment) -- what follows the scope only shows that A is left usable. */
		drawIntoOtherWindow(windowB);
	}

	std::printf("Control -- window A still renders normally after the layer is gone:\n");
	gl2d::RectangleShape fill(gl2d::Vec2(200.0f, 200.0f));
	fill.setColor(gl2d::Color(255, 128, 0));

	windowA.clear(gl2d::Color::BLACK);
	windowA.draw(fill);
	pixelIs("center", windowA, 100, 100, 255, 128, 0);
	windowA.display();

	check("no GL error over the whole run", glGetError() == GL_NO_ERROR);

	std::printf("\n%s\n", fails == 0 ? "ALL PASS" : "TESTS FAILED");
	return fails == 0 ? 0 : 1;
}
