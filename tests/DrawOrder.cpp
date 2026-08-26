#include "gl2d/Gl2d.hpp"
#include <glad/gl.h>
#include <cstdio>
#include <memory>

static const char* BLUE_FRAGMENT = R"(
#version 330 core
layout(location = 0) out vec4 o_Color;
in vec2 v_TexCoord;
uniform sampler2D u_Texture;
void main() { o_Color = vec4(0.0, 0.0, 1.0, 1.0) * texture(u_Texture, v_TexCoord); }
)";

static int failures = 0;

/* glReadPixels' origin is bottom-left; gl2d's is top-left. */
static void expect(const char* what, int screenX, int screenY, int r, int g, int b) {
	unsigned char p[4] = {0, 0, 0, 0};
	glReadPixels(screenX, 200 - screenY, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, p);
	bool ok = std::abs(p[0] - r) < 40 && std::abs(p[1] - g) < 40 && std::abs(p[2] - b) < 40;
	std::printf("  %-46s %3d %3d %3d  (expected %3d %3d %3d)  %s\n", what, p[0], p[1], p[2], r, g, b,
			ok ? "OK" : "FAIL");
	if (!ok) ++failures;
}

int main() {
	gl2d::RenderWindow window(gl2d::WindowProps("DrawOrder", 200, 200));

	/* Window creation fails with no display (headless CI, no X server). The library degrades
	 * correctly -- every draw call becomes a no-op -- but the raw GL calls below would run through
	 * function pointers glad never got to load. 77 is CTest's conventional "skipped" code. */
	if (!window.getNativeWindow()) {
		std::printf("SKIP: no OpenGL context available\n");
		return 77;
	}
	auto blueShader = std::make_shared<gl2d::Shader>(gl2d::RenderWindow::getDefaultVertexSource(),
			BLUE_FRAGMENT);

	/* --- draw order across the batched, custom-shader and circle paths --- */
	std::printf("Draw order, and returning to the default shader:\n");
	window.clear(gl2d::Color(0, 0, 0));

	gl2d::RectangleShape red(gl2d::Vec2(200.0f, 200.0f));
	red.setColor(gl2d::Color::RED);
	gl2d::RectangleShape custom(gl2d::Vec2(100.0f, 100.0f));
	gl2d::CircleShape green(25.0f);
	green.setColor(gl2d::Color::GREEN);
	gl2d::RectangleShape yellow(gl2d::Vec2(50.0f, 50.0f));
	yellow.setPosition(gl2d::Vec2(150.0f, 150.0f));
	yellow.setColor(gl2d::Color::YELLOW);

	window.draw(red);                 /* batched             */
	window.draw(custom, blueShader);  /* immediate           */
	window.draw(green);               /* immediate           */
	window.draw(yellow);              /* batched, afterwards */
	window.setView(window.getView()); /* forces the flush    */
	glFinish();

	expect("batched red underneath everything else", 180, 20, 255, 0, 0);
	expect("custom shader on top of the red", 75, 75, 0, 0, 255);
	expect("circle on top of the custom shader", 25, 25, 0, 255, 0);
	expect("quad batched AFTER the immediate path", 175, 175, 255, 255, 0);

	/* --- setView flushes using the previous view --- */
	std::printf("setView flushes using the previous view:\n");
	window.clear(gl2d::Color(0, 0, 0));

	gl2d::RectangleShape a(gl2d::Vec2(50.0f, 50.0f));
	a.setColor(gl2d::Color::RED);
	gl2d::RectangleShape b(gl2d::Vec2(50.0f, 50.0f));
	b.setPosition(gl2d::Vec2(0.0f, 200.0f));
	b.setColor(gl2d::Color::GREEN);

	window.draw(a);
	/* Under this new view `a` would be off-screen: if it stays visible, it was flushed with the
	 * previous one. */
	window.setView(gl2d::View(gl2d::Vec2(100.0f, 200.0f), gl2d::Vec2(200.0f, 200.0f)));
	window.draw(b);
	window.setView(window.getView());
	glFinish();

	expect("quad submitted before setView, original view", 25, 25, 255, 0, 0);
	expect("quad submitted after setView, new view", 25, 125, 0, 255, 0);

	/* --- texture slots release their textures once the batch is flushed --- */
	std::printf("Texture slot release:\n");
	auto texture = std::make_shared<gl2d::Texture2D>(2, 2);
	uint32_t pixels[4] = {0xffffffff, 0xffffffff, 0xffffffff, 0xffffffff};
	texture->setData(pixels, sizeof(pixels));

	window.clear(gl2d::Color(0, 0, 0));
	{
		gl2d::Sprite sprite(texture);
		window.draw(sprite);
		window.setView(window.getView()); /* flush -> startQuadBatch -> slots reset */
	}
	long count = texture.use_count();
	bool ok = count == 1;
	std::printf("  %-46s use_count=%ld (expected 1)  %s\n", "texture released after the flush", count,
			ok ? "OK" : "FAIL");
	if (!ok) ++failures;

	std::printf("\n%s\n", failures == 0 ? "ALL PASS" : "TESTS FAILED");
	return failures == 0 ? 0 : 1;
}
