#include "gl2d/Gl2d.hpp"
#include <glad/gl.h>
#include <GLFW/glfw3.h>
#include <chrono>
#include <cstdio>
#include <thread>

/* RenderWindow's framebuffer-size callback used to call glViewport(0, 0, width, height) on whatever
 * framebuffer happened to be bound, leaving the correct viewport to the next clear(). Two ways that
 * went wrong mid-frame, each checked below:
 * - the active view has a sub-viewport (split-screen): what is drawn after the resize, before the
 *   next clear(), spilled over the whole window;
 * - a RenderTexture is the active target: its viewport became the window's size, rescaling the rest
 *   of that pass. */

static int fails = 0;
static void check(const char* what, bool ok) {
	std::printf("  %-58s %s\n", what, ok ? "OK" : "FAIL");
	if (!ok) ++fails;
}

static void readPixel(gl2d::RenderWindow& window, int x, int y, uint8_t (&rgba)[4]) {
	window.readPixels(gl2d::IntRect(x, y, 1, 1), rgba);
}

static bool isRed(const uint8_t (&rgba)[4]) {
	return rgba[0] == 255 && rgba[1] == 0 && rgba[2] == 0;
}

/* Resizes the window and pumps events until the matching Resized event arrives (the framebuffer-size
 * callback has then run). */
static bool resizeTo(gl2d::RenderWindow& window, int width, int height) {
	glfwSetWindowSize(window.getNativeWindow(), width, height);
	auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(3);
	while (std::chrono::steady_clock::now() < deadline) {
		while (std::optional<gl2d::Event> event = window.pollEvent()) {
			if (const auto* resized = event->getIf<gl2d::Event::Resized>()) {
				if (resized->width == width && resized->height == height) {
					return true;
				}
			}
		}
		std::this_thread::sleep_for(std::chrono::milliseconds(10));
	}
	return false;
}

int main() {
	gl2d::RenderWindow window(gl2d::WindowProps("ResizeViewport", 200, 200));
	if (!window.getNativeWindow()) {
		std::printf("SKIP: no OpenGL context available\n");
		return 77;
	}

	const gl2d::Color background(0, 0, 255);
	const gl2d::Color red(255, 0, 0);
	uint8_t pixel[4];

	std::printf("A resize keeps the active view's sub-viewport:\n");
	gl2d::View leftHalf = window.getDefaultView();
	leftHalf.setViewport(gl2d::Vec2(0.0f, 0.0f), gl2d::Vec2(0.5f, 1.0f));
	window.setView(leftHalf);
	window.clear(background);

	if (!resizeTo(window, 240, 240)) {
		std::printf("SKIP: the window manager did not resize the window\n");
		return 77;
	}

	/* Covers the whole view: it may only reach the left half of the window (x < 120). No clear()
	 * between the resize and this draw -- that is what used to re-apply the viewport. */
	gl2d::RectangleShape full(leftHalf.getSize());
	full.setColor(red);
	window.draw(full);
	window.setRenderTarget();

	readPixel(window, 60, 100, pixel);
	check("left half (inside the viewport) is drawn", isRed(pixel));
	readPixel(window, 180, 100, pixel);
	check("right half (outside the viewport) is left alone", !isRed(pixel));

	std::printf("A resize leaves an active RenderTexture's viewport alone:\n");
	window.setView(window.getDefaultView());
	gl2d::RenderTexture target(64, 64);
	check("render texture is valid", target.isValid());
	window.clear(target, background);

	if (!resizeTo(window, 280, 280)) {
		std::printf("SKIP: the window manager did not resize the window\n");
		return 77;
	}

	/* The top-left quarter of the texture, in its own 64x64 view. */
	gl2d::RectangleShape quarter(gl2d::Vec2(32.0f, 32.0f));
	quarter.setColor(red);
	window.draw(quarter);
	window.display(target);

	readPixel(window, 16, 16, pixel);
	check("top-left quarter is drawn", isRed(pixel));
	readPixel(window, 48, 48, pixel);
	check("bottom-right quarter is left alone",
			pixel[0] == background.r && pixel[1] == background.g && pixel[2] == background.b);

	window.setRenderTarget();
	check("no GL error", glGetError() == GL_NO_ERROR);

	std::printf("\n%s\n", fails == 0 ? "ALL PASS" : "TESTS FAILED");
	return fails == 0 ? 0 : 1;
}
