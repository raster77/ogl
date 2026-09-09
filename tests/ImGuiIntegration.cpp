#include "gl2d/Gl2d.hpp"
#include "imgui.h"
#include <glad/gl.h>
#include <cstdio>

static int failures = 0;

static void check(const char* what, bool ok) {
	std::printf("  %-70s %s\n", what, ok ? "OK" : "FAIL");
	if (!ok) ++failures;
}

static void readPixel(gl2d::RenderWindow& window, int x, int y, uint8_t (&out)[4]) {
	window.readPixels(gl2d::IntRect(x, y, 1, 1), out);
}

int main() {
	gl2d::RenderWindow window(gl2d::WindowProps("ImGuiIntegration", 200, 200));

	/* Window creation fails with no display (headless CI, no X server): the library degrades
	 * correctly, but the raw GL calls below would run through function pointers glad never got to
	 * load. 77 is CTest's conventional "skipped" code. */
	if (!window.getNativeWindow()) {
		std::printf("SKIP: no OpenGL context available\n");
		return 77;
	}

	{
		gl2d::ImGuiLayer ui(window);
		check("ImGuiLayer on a valid window initializes", ui.isValid());

		/* Drain any GL error left over from window/context creation before the check below. */
		while (glGetError() != GL_NO_ERROR) {
		}

		/* Full frame roundtrip: newFrame -> a widget -> clear -> a scene draw -> render -> display,
		 * leaving no GL error behind. */
		ui.newFrame();
		ImGui::Begin("test");
		ImGui::Text("hello");
		ImGui::End();

		gl2d::RectangleShape quad(gl2d::Vec2(200.0f, 200.0f));
		quad.setColor(gl2d::Color::RED);

		window.clear(gl2d::Color::BLACK);
		window.draw(quad);
		ui.render();
		window.display();

		check("a full ImGuiLayer frame leaves no GL error", glGetError() == GL_NO_ERROR);

		/* Draw-order regression (CLAUDE.md, ImGuiLayer invariant): the scene must be flushed to the
		 * framebuffer *before* ImGui's own draw data, never after -- there is no depth test in 2D,
		 * so submission order is drawing order. A render() that forgot RenderWindow::setRenderTarget()
		 * would leave the red quad sitting unflushed in the batch while ImGui's immediate draw call
		 * runs right away; the quad would only reach the screen later (whenever something else next
		 * triggers a flush), landing on TOP of the UI instead of underneath it. */
		ui.newFrame();
		ImGui::GetForegroundDrawList()->AddRectFilled(
				ImVec2(0.0f, 0.0f), ImVec2(200.0f, 200.0f), IM_COL32(0, 255, 0, 255));

		window.clear(gl2d::Color::BLACK);
		window.draw(quad);
		ui.render();

		uint8_t center[4];
		readPixel(window, 100, 100, center);
		check("the scene is flushed before ImGui's draw data, not after",
				center[1] > 200 && center[0] < 50);

		window.display();

		/* A gl2d draw issued after render() must still work correctly -- render() (and ImGui's own
		 * state save/restore around RenderDrawData) must leave no GL state (blend, program, VAO...)
		 * that breaks the next ordinary draw. */
		gl2d::RectangleShape blueQuad(gl2d::Vec2(200.0f, 200.0f));
		blueQuad.setColor(gl2d::Color::BLUE);

		window.clear(gl2d::Color::BLACK);
		window.draw(blueQuad);

		uint8_t afterRender[4];
		readPixel(window, 100, 100, afterRender);
		check("a gl2d draw after render() still renders correctly",
				afterRender[2] > 200 && afterRender[0] < 50);

		window.display();
	}
	/* The first ImGuiLayer is destroyed here (end of scope), freeing the global ImGui context. */

	{
		gl2d::ImGuiLayer outer(window);
		check("outer layer re-initializes after the first was destroyed", outer.isValid());

		gl2d::ImGuiLayer inner(window);
		check("a second concurrent ImGuiLayer fails cleanly instead of crashing",
				!inner.isValid());
	}

	std::printf("\n%s\n", failures == 0 ? "ALL PASS" : "TESTS FAILED");
	return failures == 0 ? 0 : 1;
}
