#include "gl2d/Gl2d.hpp"
#include <glad/gl.h>
#include <cstdio>
#include <cstdlib>
#include <memory>

static int failures = 0;

/* glReadPixels' origin is bottom-left; gl2d's is top-left. */
static void expect(const char* what, int screenX, int screenY, int windowHeight, int r, int g, int b) {
	unsigned char p[4] = {0, 0, 0, 0};
	glReadPixels(screenX, windowHeight - 1 - screenY, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, p);
	bool ok = std::abs(p[0] - r) < 40 && std::abs(p[1] - g) < 40 && std::abs(p[2] - b) < 40;
	std::printf("  %-52s %3d %3d %3d  (expected %3d %3d %3d)  %s\n", what, p[0], p[1], p[2], r, g, b,
			ok ? "OK" : "FAIL");
	if (!ok) ++failures;
}

/* Passes its input through unchanged, but still goes through the pass-vs-file v_TexCoord.y swap
 * ShaderEffect documents (post-processing.md, section 3.1) -- what this test exists to catch: get
 * that swap wrong (or miss it) and the square below flips to the bottom-left instead. */
static const char* IDENTITY_FRAGMENT = R"(
#version 330 core
layout(location = 0) out vec4 o_Color;
in vec4 v_Color;
in vec2 v_TexCoord;
uniform sampler2D u_Texture;
void main() { o_Color = texture(u_Texture, v_TexCoord) * v_Color; }
)";

static void renderAndCheck(gl2d::RenderWindow& window, gl2d::PostProcessChain& chain,
		gl2d::RectangleShape& square, const char* label) {
	chain.clear(gl2d::Color::BLACK);
	window.draw(square);
	chain.display();
	glFinish();

	char what[128];
	std::snprintf(what, sizeof(what), "%s: top-left square stays top-left", label);
	expect(what, 10, 10, 200, 255, 0, 0);

	std::snprintf(what, sizeof(what), "%s: bottom-right stays background", label);
	expect(what, 190, 190, 200, 0, 0, 0);
}

int main() {
	gl2d::RenderWindow window(gl2d::WindowProps("PostProcessIdentity", 200, 200));

	/* Window creation fails with no display (headless CI, no X server); see tests/README.md. */
	if (!window.getNativeWindow()) {
		std::printf("SKIP: no OpenGL context available\n");
		return 77;
	}

	gl2d::PostProcessChain chain(window, 200, 200);

	gl2d::RectangleShape square(gl2d::Vec2(40.0f, 40.0f));
	square.setColor(gl2d::Color::RED);

	std::printf("Zero effects:\n");
	renderAndCheck(window, chain, square, "0 effects");

	std::printf("One identity effect:\n");
	chain.addEffect(std::make_shared<gl2d::ShaderEffect>(IDENTITY_FRAGMENT));
	renderAndCheck(window, chain, square, "1 effect");

	std::printf("Two identity effects:\n");
	chain.addEffect(std::make_shared<gl2d::ShaderEffect>(IDENTITY_FRAGMENT));
	renderAndCheck(window, chain, square, "2 effects");

	std::printf("\n%s\n", failures == 0 ? "ALL PASS" : "TESTS FAILED");
	return failures == 0 ? 0 : 1;
}
