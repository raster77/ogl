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

/* Rotates channels (r, g, b) -> (b, r, g); applied twice to red (1, 0, 0) gives blue (0, 0, 1) --
 * two applications of a non-involutory transform, so which target the ping-pong actually reads from
 * on the second pass matters for the result, not just the general direction. */
static const char* ROTATE_CHANNELS_FRAGMENT = R"(
#version 330 core
layout(location = 0) out vec4 o_Color;
in vec4 v_Color;
in vec2 v_TexCoord;
uniform sampler2D u_Texture;
void main() {
	vec4 c = texture(u_Texture, v_TexCoord) * v_Color;
	o_Color = vec4(c.b, c.r, c.g, c.a);
}
)";

/* Outputs green only where both the twice-rotated source and the untouched scene match their
 * expected colors -- catching either the scene texture being aliased with a ping-pong target
 * (section 3.2/4.4), or texture unit 1 (the scene input) not surviving until the draw call
 * (post-processing.md, section 3.5). */
static const char* COMPOSITE_FRAGMENT = R"(
#version 330 core
layout(location = 0) out vec4 o_Color;
in vec4 v_Color;
in vec2 v_TexCoord;
uniform sampler2D u_Texture;
uniform sampler2D u_Scene;
void main() {
	vec4 src = texture(u_Texture, v_TexCoord);
	vec4 scene = texture(u_Scene, v_TexCoord);
	bool sceneIsOriginalRed = scene.r > 0.5 && scene.g < 0.5 && scene.b < 0.5;
	bool srcIsTwiceRotatedBlue = src.b > 0.5 && src.r < 0.5 && src.g < 0.5;
	o_Color = vec4(0.0, (sceneIsOriginalRed && srcIsTwiceRotatedBlue) ? 1.0 : 0.0, 0.0, 1.0);
}
)";

int main() {
	gl2d::RenderWindow window(gl2d::WindowProps("PostProcessSceneInput", 200, 200));

	if (!window.getNativeWindow()) {
		std::printf("SKIP: no OpenGL context available\n");
		return 77;
	}

	gl2d::PostProcessChain chain(window, 200, 200);

	auto composite = std::make_shared<gl2d::ShaderEffect>(COMPOSITE_FRAGMENT);
	composite->setSceneInput("u_Scene");

	chain.addEffect(std::make_shared<gl2d::ShaderEffect>(ROTATE_CHANNELS_FRAGMENT));
	chain.addEffect(std::make_shared<gl2d::ShaderEffect>(ROTATE_CHANNELS_FRAGMENT));
	chain.addEffect(composite);

	gl2d::RectangleShape square(gl2d::Vec2(200.0f, 200.0f));
	square.setColor(gl2d::Color::RED);

	chain.clear(gl2d::Color::BLACK);
	window.draw(square);
	chain.display();
	glFinish();

	expect("scene untouched by ping-pong, and unit 1 survived the draw", 100, 100, 200, 0, 255, 0);

	std::printf("\n%s\n", failures == 0 ? "ALL PASS" : "TESTS FAILED");
	return failures == 0 ? 0 : 1;
}
