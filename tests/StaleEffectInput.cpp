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
	std::printf("  %-58s %3d %3d %3d  (expected %3d %3d %3d)  %s\n", what, p[0], p[1], p[2], r, g, b,
			ok ? "OK" : "FAIL");
	if (!ok) ++failures;
}

/* Outputs the first extra input as-is, so the pixel read back names the texture unit u_A is pointing
 * at: the red input it was given, the green one that took its unit over, or the pass source on
 * unit 0. */
static const char* SHOW_INPUT_A_FRAGMENT = R"(
#version 330 core
layout(location = 0) out vec4 o_Color;
in vec4 v_Color;
in vec2 v_TexCoord;
uniform sampler2D u_Texture;
uniform sampler2D u_A;
uniform sampler2D u_B;
void main() {
	vec4 a = texture(u_A, v_TexCoord);
	vec4 b = texture(u_B, v_TexCoord);
	o_Color = vec4(a.rgb, 1.0);

	/* Never taken: a texture fetch cannot be constant-folded, so this is what keeps u_B and
	 * u_Texture from being optimized out of the program -- u_B has to stay a real sampler uniform,
	 * since the point of the test is that it takes unit 1 over on the second frame. */
	if (b.r > 2.0) {
		o_Color = texture(u_Texture, v_TexCoord);
	}
}
)";

static std::shared_ptr<gl2d::Texture2D> solidTexture(unsigned char r, unsigned char g, unsigned char b) {
	auto texture = std::make_shared<gl2d::Texture2D>(1, 1);
	unsigned char pixel[4] = {r, g, b, 255};
	texture->setData(pixel, sizeof(pixel));
	return texture;
}

int main() {
	gl2d::RenderWindow window(gl2d::WindowProps("StaleEffectInput", 200, 200));

	if (!window.getNativeWindow()) {
		std::printf("SKIP: no OpenGL context available\n");
		return 77;
	}

	gl2d::PostProcessChain chain(window, 200, 200);

	auto effect = std::make_shared<gl2d::ShaderEffect>(SHOW_INPUT_A_FRAGMENT);
	chain.addEffect(effect);

	std::shared_ptr<gl2d::Texture2D> red = solidTexture(255, 0, 0);
	std::shared_ptr<gl2d::Texture2D> green = solidTexture(0, 255, 0);

	/* An allocation that failed: setInput accepts it (it is not a null pointer, which would mean
	 * "remove the input"), and apply only finds out at draw time. */
	auto broken = std::make_shared<gl2d::Texture2D>("tests/no-such-file-on-purpose.png");
	if (broken->isValid()) {
		std::printf("  unexpected: a texture loaded from a missing file reports itself valid   FAIL\n");
		return 1;
	}

	/* The scene the chain feeds the pass on unit 0 -- distinct from both extra inputs, so it names
	 * itself in the read-back. */
	gl2d::RectangleShape square(gl2d::Vec2(200.0f, 200.0f));
	square.setColor(gl2d::Color::BLUE);

	std::printf("Both inputs valid:\n");
	effect->setInput("u_A", red);
	effect->setInput("u_B", green);

	chain.clear(gl2d::Color::BLACK);
	window.draw(square);
	chain.display();
	glFinish();

	expect("u_A samples the red texture it was given", 100, 100, 200, 255, 0, 0);

	std::printf("u_A's texture turned invalid, u_B inherits its unit:\n");
	effect->setInput("u_A", broken);

	chain.clear(gl2d::Color::BLACK);
	window.draw(square);
	chain.display();
	glFinish();

	/* Without the reset, u_A would still hold the unit the first frame gave it (1), which u_B now
	 * owns -- the pass would silently sample green, the wrong input, rather than nothing. */
	expect("u_A falls back to unit 0 (the blue scene), not to u_B's green", 100, 100, 200, 0, 0, 255);

	std::printf("\n%s\n", failures == 0 ? "ALL PASS" : "TESTS FAILED");
	return failures == 0 ? 0 : 1;
}
