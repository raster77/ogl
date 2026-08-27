#include "gl2d/Gl2d.hpp"
#include <glad/gl.h>
#include <cstdio>
#include <cstdlib>
#include <memory>

static int failures = 0;

static void check(const char* what, bool ok) {
	std::printf("  %-52s %s\n", what, ok ? "OK" : "FAIL");
	if (!ok) ++failures;
}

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
	gl2d::RenderWindow window(gl2d::WindowProps("PostProcessResize", 200, 200));

	if (!window.getNativeWindow()) {
		std::printf("SKIP: no OpenGL context available\n");
		return 77;
	}

	/* Drained once up front: this test relies on glGetError() below reflecting only what this test
	 * itself does, not whatever accumulated during window/context creation. */
	while (glGetError() != GL_NO_ERROR) {
	}

	gl2d::PostProcessChain chain(window, 200, 200);
	chain.addEffect(std::make_shared<gl2d::ShaderEffect>(IDENTITY_FRAGMENT));

	gl2d::RectangleShape square(gl2d::Vec2(40.0f, 40.0f));
	square.setColor(gl2d::Color::RED);

	chain.clear(gl2d::Color::BLACK);
	window.draw(square);
	chain.display();
	glFinish();

	expect("renders correctly before any resize", 20, 20, 200, 255, 0, 0);
	check("no GL error after the first frame", glGetError() == GL_NO_ERROR);

	std::shared_ptr<gl2d::Texture2D> beforeResult = chain.getResult();
	chain.resize(200, 200);
	std::shared_ptr<gl2d::Texture2D> afterNoOpResize = chain.getResult();
	check("resize to the same size is a no-op", beforeResult.get() == afterNoOpResize.get());

	chain.resize(100, 100);
	check("getWidth()/getHeight() reflect the new size",
			chain.getWidth() == 100 && chain.getHeight() == 100);

	chain.clear(gl2d::Color::BLACK);
	window.draw(square);
	chain.display();
	glFinish();

	check("no GL error after resizing and re-rendering", glGetError() == GL_NO_ERROR);
	/* The chain is now half the window's size: the blit rescales it back up (see resize()'s
	 * documentation), so the square still lands top-left, just softened at its edge. */
	expect("still renders after a resize", 20, 20, 200, 255, 0, 0);

	/* --- resize() and the scene's view (code-review-before-commit.md, section 1.2) --- */
	std::printf("resize() and the chain's view:\n");

	gl2d::PostProcessChain viewedChain(window, 200, 200);
	gl2d::View customView(gl2d::Vec2(20.0f, 20.0f), gl2d::Vec2(40.0f, 40.0f));
	viewedChain.setView(customView);
	viewedChain.resize(100, 100);

	check("a camera set via setView survives resize()",
			viewedChain.getView().getCenter().x == customView.getCenter().x
			&& viewedChain.getView().getCenter().y == customView.getCenter().y
			&& viewedChain.getView().getSize().x == customView.getSize().x
			&& viewedChain.getView().getSize().y == customView.getSize().y);

	gl2d::PostProcessChain unviewedChain(window, 200, 200);
	unviewedChain.resize(100, 100);
	const gl2d::View& defaultAfterResize = unviewedChain.getDefaultView();

	check("a chain that never called setView keeps matching the new size after resize()",
			unviewedChain.getView().getCenter().x == defaultAfterResize.getCenter().x
			&& unviewedChain.getView().getCenter().y == defaultAfterResize.getCenter().y
			&& unviewedChain.getView().getSize().x == defaultAfterResize.getSize().x
			&& unviewedChain.getView().getSize().y == defaultAfterResize.getSize().y);

	std::printf("\n%s\n", failures == 0 ? "ALL PASS" : "TESTS FAILED");
	return failures == 0 ? 0 : 1;
}
