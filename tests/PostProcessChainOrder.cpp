#include "gl2d/Gl2d.hpp"
#include <glad/gl.h>
#include <cstdio>
#include <cstdlib>
#include <memory>

static int failures = 0;

static void expect(const char* what, int screenX, int screenY, int windowHeight, int r, int g, int b) {
	unsigned char p[4] = {0, 0, 0, 0};
	glReadPixels(screenX, windowHeight - 1 - screenY, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, p);
	bool ok = std::abs(p[0] - r) < 40 && std::abs(p[1] - g) < 40 && std::abs(p[2] - b) < 40;
	std::printf("  %-52s %3d %3d %3d  (expected %3d %3d %3d)  %s\n", what, p[0], p[1], p[2], r, g, b,
			ok ? "OK" : "FAIL");
	if (!ok) ++failures;
}

/* Zeroes green and blue: applied to white, gives red. */
static const char* KEEP_RED_FRAGMENT = R"(
#version 330 core
layout(location = 0) out vec4 o_Color;
in vec4 v_Color;
in vec2 v_TexCoord;
uniform sampler2D u_Texture;
void main() {
	vec4 c = texture(u_Texture, v_TexCoord) * v_Color;
	o_Color = vec4(c.r, 0.0, 0.0, c.a);
}
)";

/* Swaps red and blue: a no-op on white, and a no-op on the pure red KEEP_RED_FRAGMENT already
 * produces (its blue channel is already zero). The two effects only disagree once composed in a
 * particular order -- see main() -- which is exactly what makes insertion order observable here. */
static const char* SWAP_RB_FRAGMENT = R"(
#version 330 core
layout(location = 0) out vec4 o_Color;
in vec4 v_Color;
in vec2 v_TexCoord;
uniform sampler2D u_Texture;
void main() {
	vec4 c = texture(u_Texture, v_TexCoord) * v_Color;
	o_Color = vec4(c.b, c.g, c.r, c.a);
}
)";

int main() {
	gl2d::RenderWindow window(gl2d::WindowProps("PostProcessChainOrder", 200, 200));

	if (!window.getNativeWindow()) {
		std::printf("SKIP: no OpenGL context available\n");
		return 77;
	}

	gl2d::PostProcessChain chain(window, 200, 200);

	auto keepRed = std::make_shared<gl2d::ShaderEffect>(KEEP_RED_FRAGMENT);
	auto swapRedBlue = std::make_shared<gl2d::ShaderEffect>(SWAP_RB_FRAGMENT);

	gl2d::RectangleShape square(gl2d::Vec2(200.0f, 200.0f));
	square.setColor(gl2d::Color::WHITE);

	std::printf("keepRed then swapRedBlue: white -> red -> blue\n");
	chain.addEffect(keepRed);
	chain.addEffect(swapRedBlue);

	chain.clear(gl2d::Color::BLACK);
	window.draw(square);
	chain.display();
	glFinish();
	expect("insertion order (keepRed, swap) gives blue", 100, 100, 200, 0, 0, 255);

	std::printf("swapRedBlue then keepRed: white -> white -> red\n");
	chain.clearEffects();
	chain.addEffect(swapRedBlue);
	chain.addEffect(keepRed);

	chain.clear(gl2d::Color::BLACK);
	window.draw(square);
	chain.display();
	glFinish();
	expect("reversed order (swap, keepRed) gives red", 100, 100, 200, 255, 0, 0);

	std::printf("\n%s\n", failures == 0 ? "ALL PASS" : "TESTS FAILED");
	return failures == 0 ? 0 : 1;
}
