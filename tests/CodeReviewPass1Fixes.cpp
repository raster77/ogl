#include "gl2d/Gl2d.hpp"
#include <glad/gl.h>
#include <cstdio>
#include <cstdlib>
#include <memory>

/* Written while applying ../cr-1.md.
 *
 * 1. A RenderTexture destroyed while it is the window's active target must not leave
 *    activeRenderView / the bound framebuffer pointing at it: the next draw lands in the window.
 * 2. clear() wipes the whole target even when a scissor rectangle is left active, and the scissor
 *    is still active afterwards.
 * 3. A RenderTexture built without a stencil buffer is valid and clearable.
 * 4. An invalid Shader's setters and bind() raise no GL error.
 * 5. A PrimitiveCache drawn in one window and then another rebuilds instead of reusing a VAO of
 *    the wrong context. */

static int failures = 0;

static void check(const char* what, bool ok) {
	std::printf("  %-66s %s\n", what, ok ? "OK" : "FAIL");
	if (!ok) ++failures;
}

static void expectPixel(gl2d::RenderWindow& window, const char* what, int x, int y, int r, int g, int b) {
	/* Flushes anything still batched into the window before reading it back. */
	window.setRenderTarget();
	unsigned char out[4] = { 0, 0, 0, 0 };
	window.readPixels(gl2d::IntRect(x, y, 1, 1), out);
	bool ok = std::abs(out[0] - r) <= 2 && std::abs(out[1] - g) <= 2 && std::abs(out[2] - b) <= 2;
	std::printf("  %-66s %3d %3d %3d  (expected %3d %3d %3d)  %s\n", what, out[0], out[1], out[2],
			r, g, b, ok ? "OK" : "FAIL");
	if (!ok) ++failures;
}

int main() {
	gl2d::WindowProps props("CodeReviewPass1Fixes", 200, 200);
	gl2d::RenderWindow window(props);

	if (!window.getNativeWindow()) {
		std::printf("SKIP: no OpenGL context available\n");
		return 77;
	}

	std::printf("1. RenderTexture destroyed while active:\n");
	window.clear(gl2d::Color(0, 0, 0));
	{
		gl2d::RenderTexture target(64, 64);
		window.clear(target, gl2d::Color(0, 0, 255));

		/* Pending quad for the target, flushed into it by the destructor's switch. */
		gl2d::RectangleShape pending(gl2d::Vec2(10.0f, 10.0f));
		pending.setColor(gl2d::Color(255, 255, 255));
		window.draw(pending);
	}
	int framebuffer = -1;
	glGetIntegerv(GL_FRAMEBUFFER_BINDING, &framebuffer);
	check("window framebuffer is bound after the target is destroyed", framebuffer == 0);

	gl2d::RectangleShape after(gl2d::Vec2(100.0f, 100.0f));
	after.setColor(gl2d::Color(255, 0, 0));
	window.draw(after);
	expectPixel(window, "next draw lands in the window", 50, 50, 255, 0, 0);

	std::printf("2. clear() ignores the scissor:\n");
	window.clear(gl2d::Color(255, 0, 0));
	window.setScissor(gl2d::IntRect(0, 0, 20, 20));
	window.clear(gl2d::Color(0, 0, 255));
	check("scissor is still set after clear()", window.getScissor().has_value());
	window.resetScissor();
	expectPixel(window, "pixel outside the old scissor was cleared", 150, 150, 0, 0, 255);
	expectPixel(window, "pixel inside the old scissor was cleared", 5, 5, 0, 0, 255);

	std::printf("3. RenderTexture without stencil:\n");
	{
		gl2d::RenderTexture plain(32, 32, gl2d::Texture2D::Format::RGBA, false);
		check("is valid", plain.isValid());
		window.clear(plain, gl2d::Color(10, 20, 30));
		window.display(plain);
		check("clearing raised no GL error", glGetError() == GL_NO_ERROR);
	}

	std::printf("4. Invalid shader:\n");
	{
		gl2d::Shader broken("not glsl", "not glsl");
		check("is invalid", !broken.isValid());
		while (glGetError() != GL_NO_ERROR) {
		}
		broken.bind();
		broken.setFloat("u_Value", 1.0f);
		broken.setMat4("u_ViewProjection", gl2d::Mat4::identity());
		check("bind and setters raised no GL error", glGetError() == GL_NO_ERROR);
		check("hasUniform is false", !broken.hasUniform("u_Value"));
	}

	std::printf("5. PrimitiveCache across two windows:\n");
	{
		gl2d::RenderWindow second(gl2d::WindowProps("CodeReviewPass1Fixes 2", 200, 200));
		if (second.getNativeWindow()) {
			gl2d::PrimitiveArray points(gl2d::PrimitiveType::Triangles);
			points.append(gl2d::Vertex(gl2d::Vec2(0.0f, 0.0f), gl2d::Color(0, 255, 0)));
			points.append(gl2d::Vertex(gl2d::Vec2(100.0f, 0.0f), gl2d::Color(0, 255, 0)));
			points.append(gl2d::Vertex(gl2d::Vec2(0.0f, 100.0f), gl2d::Color(0, 255, 0)));

			window.clear(gl2d::Color(0, 0, 0));
			window.draw(points);
			expectPixel(window, "first window draws the array", 20, 20, 0, 255, 0);

			second.clear(gl2d::Color(0, 0, 0));
			second.draw(points);
			expectPixel(second, "second window draws the same array", 20, 20, 0, 255, 0);

			window.clear(gl2d::Color(0, 0, 0));
			window.draw(points);
			expectPixel(window, "back in the first window", 20, 20, 0, 255, 0);
		} else {
			std::printf("  (second window unavailable, skipped)\n");
		}
	}

	std::printf(failures == 0 ? "PASS\n" : "FAIL (%d)\n", failures);
	return failures == 0 ? 0 : 1;
}
