#include "gl2d/Gl2d.hpp"
#include <glad/gl.h>
#include <cstdio>
#include <cstdlib>
#include <memory>

/*
 * Regression test for section 1.1 of an earlier code review (code-review-before-commit.md, not kept): a RenderTexture constructed mid-frame
 * (here, indirectly, via PostProcessChain::addEffect lazily allocating its ping-pong targets) used to
 * leave the window's own framebuffer bound afterwards instead of restoring whichever target was
 * actually active -- silently redirecting the pending batch into the window, which the final blit then
 * overwrites, losing the frame's scene.
 */

static int failures = 0;

static void expect(const char* what, int screenX, int screenY, int windowHeight, int r, int g, int b) {
	unsigned char p[4] = {0, 0, 0, 0};
	glReadPixels(screenX, windowHeight - 1 - screenY, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, p);
	bool ok = std::abs(p[0] - r) < 40 && std::abs(p[1] - g) < 40 && std::abs(p[2] - b) < 40;
	std::printf("  %-52s %3d %3d %3d  (expected %3d %3d %3d)  %s\n", what, p[0], p[1], p[2], r, g, b,
			ok ? "OK" : "FAIL");
	if (!ok) ++failures;
}

static const char* IDENTITY_FRAGMENT = R"(
#version 330 core
layout(location = 0) out vec4 o_Color;
in vec4 v_Color;
in vec2 v_TexCoord;
uniform sampler2D u_Texture;
void main() { o_Color = texture(u_Texture, v_TexCoord) * v_Color; }
)";

int main() {
	gl2d::RenderWindow window(gl2d::WindowProps("PostProcessMidFrameMutation", 200, 200));

	if (!window.getNativeWindow()) {
		std::printf("SKIP: no OpenGL context available\n");
		return 77;
	}

	gl2d::PostProcessChain chain(window, 200, 200);

	gl2d::RectangleShape square(gl2d::Vec2(40.0f, 40.0f));
	square.setColor(gl2d::Color::RED);

	/* addEffect() called between clear() and display() -- the exact ordering a caller toggling an
	 * effect from UI drawn within the same frame would produce, and the case examples/postprocess's
	 * own rebuildChain() happens to avoid by only ever running from the event loop, before clear(). */
	chain.clear(gl2d::Color::BLACK);
	window.draw(square);
	chain.addEffect(std::make_shared<gl2d::ShaderEffect>(IDENTITY_FRAGMENT));
	chain.display();
	glFinish();

	expect("scene survives an addEffect() between clear() and display()", 10, 10, 200, 255, 0, 0);

	/* Same hazard, the other trigger named in section 1.1: resize() called mid-frame also replaces the
	 * scene target while it is the currently active render target -- deleting its framebuffer while
	 * bound implicitly rebinds the window's, which the fix in PostProcessChain::resize() must correct
	 * before any later draw or flush. What resize() replaces is legitimately discarded (the old,
	 * differently-sized target is gone; the red square drawn into it before resize() is not expected
	 * to survive) -- what must hold is that a draw made *after* resize() lands in the new target rather
	 * than leaking into the window and being clobbered by the final blit. */
	gl2d::PostProcessChain secondChain(window, 200, 200);
	gl2d::RectangleShape beforeResize(gl2d::Vec2(40.0f, 40.0f));
	beforeResize.setColor(gl2d::Color::RED);
	gl2d::RectangleShape afterResize(gl2d::Vec2(40.0f, 40.0f));
	afterResize.setColor(gl2d::Color::GREEN);

	secondChain.clear(gl2d::Color::BLACK);
	window.draw(beforeResize);
	secondChain.resize(150, 150);
	window.draw(afterResize);
	secondChain.display();
	glFinish();

	expect("a draw after a mid-frame resize() lands in the new target", 10, 10, 200, 0, 255, 0);

	std::printf("\n%s\n", failures == 0 ? "ALL PASS" : "TESTS FAILED");
	return failures == 0 ? 0 : 1;
}
