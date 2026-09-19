#include "gl2d/Gl2d.hpp"
#include <cstdio>
#include <cstdlib>
#include <memory>

static int failures = 0;

static void readWindowPixel(gl2d::RenderWindow& window, int x, int y, unsigned char (&out)[4]) {
	/* Flushes anything still batched into the window before reading it back. */
	window.setRenderTarget();
	window.readPixels(gl2d::IntRect(x, y, 1, 1), out);
}

static void expectNear(const char* what, const unsigned char (&actual)[4], int r, int g, int b, int tolerance) {
	bool ok = std::abs(static_cast<int>(actual[0]) - r) <= tolerance
			&& std::abs(static_cast<int>(actual[1]) - g) <= tolerance
			&& std::abs(static_cast<int>(actual[2]) - b) <= tolerance;
	std::printf("  %-62s %3d %3d %3d  (expected %3d %3d %3d +/- %d)  %s\n", what,
			actual[0], actual[1], actual[2], r, g, b, tolerance, ok ? "OK" : "FAIL");
	if (!ok) ++failures;
}

static const char* IDENTITY_FRAGMENT_SOURCE = R"(
#version 330 core

layout(location = 0) out vec4 o_Color;

in vec4 v_Color;
in vec2 v_TexCoord;

uniform sampler2D u_Texture;

void main()
{
	o_Color = texture(u_Texture, v_TexCoord) * v_Color;
}
)";

int main() {
	gl2d::RenderWindow window(gl2d::WindowProps("PostProcessClipLeftActive", 200, 200));

	if (!window.getNativeWindow()) {
		std::printf("SKIP: no OpenGL context available\n");
		return 77;
	}

	/* A Canvas::clip() still active when chain.display() runs (no restore() in between) used to
	 * carry into every effect pass and the final blit: the scissor rectangle through
	 * bindRenderTarget's re-application on each switch, and the stencil test against the
	 * ping-pong targets' own, never-cleared stencil buffers -- the mask only exists in the scene
	 * target's. The whole processed image came out black. The clip must shape the scene, and
	 * nothing else. */
	gl2d::PostProcessChain chain(window, 200, 200);
	chain.addEffect(std::make_shared<gl2d::ShaderEffect>(IDENTITY_FRAGMENT_SOURCE));

	gl2d::Canvas canvas(window);

	chain.clear(gl2d::Color::BLACK);
	canvas.save();
	canvas.beginPath();
	canvas.rect(20.0f, 20.0f, 100.0f, 100.0f);
	canvas.clip();
	canvas.setFillColor(gl2d::Color(255, 0, 0));
	canvas.fillRect(0.0f, 0.0f, 200.0f, 200.0f);
	/* Deliberately no canvas.restore() before chain.display(). */

	std::optional<gl2d::IntRect> scissorBefore = window.getScissor();
	chain.display();
	std::optional<gl2d::IntRect> scissorAfter = window.getScissor();

	unsigned char inside[4];
	readWindowPixel(window, 60, 60, inside);
	expectNear("inside the clip: the scene's fill reaches the window", inside, 255, 0, 0, 2);

	unsigned char outside[4];
	readWindowPixel(window, 160, 160, outside);
	expectNear("outside the clip: the scene was still clipped", outside, 0, 0, 0, 2);

	bool scissorRestored = scissorBefore.has_value() == scissorAfter.has_value()
			&& (!scissorBefore || (scissorBefore->left == scissorAfter->left
					&& scissorBefore->top == scissorAfter->top
					&& scissorBefore->width == scissorAfter->width
					&& scissorBefore->height == scissorAfter->height));
	std::printf("  %-62s %s\n", "chain.display() hands the caller's scissor rectangle back",
			scissorRestored ? "OK" : "FAIL");
	if (!scissorRestored) ++failures;

	/* The overlay drawn straight onto the window afterwards: the exact-shape mask lives in the scene
	 * target's stencil buffer, so it must not be tested against the window's. (The scissor, which
	 * does carry across targets by design, still bounds it to the clip's box.) */
	gl2d::RectangleShape overlay(gl2d::Vec2(200.0f, 200.0f));
	overlay.setColor(gl2d::Color(0, 255, 0));
	window.draw(overlay);

	unsigned char overlayPixel[4];
	readWindowPixel(window, 60, 60, overlayPixel);
	expectNear("an overlay after chain.display() is not stencil-tested", overlayPixel, 0, 255, 0, 2);

	canvas.restore();
	window.display();

	std::printf("\n%s\n", failures == 0 ? "ALL PASS" : "TESTS FAILED");
	return failures == 0 ? 0 : 1;
}
