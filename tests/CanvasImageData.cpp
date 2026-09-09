#include "gl2d/Gl2d.hpp"
#include <glad/gl.h>
#include <cstdio>
#include <cstdint>
#include <cstddef>

static int fails = 0;
static void check(const char* what, bool ok) {
	std::printf("  %-70s %s\n", what, ok ? "OK" : "FAIL");
	if (!ok) ++fails;
}

/* Forces the pending batch out without swapping buffers, which would leave the back buffer (what
 * glReadPixels below reads) undefined -- same trick CanvasApi.cpp/RenderWindowApi.cpp use. */
static void flush(gl2d::RenderWindow& window) {
	window.setView(window.getView());
	glFinish();
}

/* Ground truth independent of Canvas::getImageData/putImageData: a raw glReadPixels at one pixel,
 * with the same bottom-left-origin-to-top-left-origin flip tests/README.md documents. */
static void pixelIs(const char* what, int sx, int sy, int h, int r, int g, int b) {
	unsigned char p[4] = {0, 0, 0, 0};
	glReadPixels(sx, h - sy, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, p);
	bool ok = p[0] == r && p[1] == g && p[2] == b;
	std::printf("  %-70s %3d %3d %3d (expected %3d %3d %3d) %s\n", what, p[0], p[1], p[2], r, g, b,
			ok ? "OK" : "FAIL");
	if (!ok) ++fails;
}

int main() {
	gl2d::WindowProps props("CanvasImageData", 200, 200);
	gl2d::RenderWindow window(props);

	if (!window.getNativeWindow()) {
		std::printf("SKIP: no OpenGL context available\n");
		return 77;
	}
	const int w = window.getWidth();
	const int h = window.getHeight();
	gl2d::Canvas canvas(window);

	std::printf("getImageData reads exactly what fillRect drew:\n");
	window.clear(gl2d::Color(10, 10, 10));
	canvas.resetTransform();
	canvas.setFillColor(gl2d::Color(37, 128, 200));
	canvas.fillRect(40, 40, 60, 60);
	flush(window);
	{
		gl2d::ImageData captured = canvas.getImageData(50, 50, 20, 20);
		bool sizeOk = captured.getWidth() == 20 && captured.getHeight() == 20;
		bool everyPixelOk = true;
		for (std::size_t i = 0; i < captured.data.size(); i += 4) {
			if (captured.data[i + 0] != 37 || captured.data[i + 1] != 128 || captured.data[i + 2] != 200
					|| captured.data[i + 3] != 255) {
				everyPixelOk = false;
				break;
			}
		}
		check("returned ImageData has the requested size", sizeOk);
		check("every pixel inside the rect matches its fill color", everyPixelOk);
	}

	std::printf("getImageData's row order matches the real framebuffer (no vertical flip):\n");
	window.clear(gl2d::Color(0, 0, 0));
	canvas.resetTransform();
	canvas.setFillColor(gl2d::Color(230, 130, 20));
	canvas.fillRect(20, 20, 20, 10);
	canvas.setFillColor(gl2d::Color(90, 40, 180));
	canvas.fillRect(20, 30, 20, 10);
	flush(window);
	{
		gl2d::ImageData captured = canvas.getImageData(20, 20, 20, 20);
		std::size_t topRowPixel = 0;
		std::size_t bottomRowPixel = (static_cast<std::size_t>(19) * 20 + 0) * 4;
		bool topOk = captured.data[topRowPixel + 0] == 230 && captured.data[topRowPixel + 1] == 130
				&& captured.data[topRowPixel + 2] == 20;
		bool bottomOk = captured.data[bottomRowPixel + 0] == 90 && captured.data[bottomRowPixel + 1] == 40
				&& captured.data[bottomRowPixel + 2] == 180;
		check("row 0 (buffer's top row) is the orange half drawn on screen's top", topOk);
		check("the last row (buffer's bottom row) is the purple half drawn on screen's bottom", bottomOk);
	}

	std::printf("negative width/height normalize like the real API's getImageData:\n");
	{
		window.clear(gl2d::Color(0, 0, 0));
		canvas.resetTransform();
		canvas.setFillColor(gl2d::Color(12, 200, 64));
		canvas.fillRect(50, 50, 20, 20);
		flush(window);

		gl2d::ImageData fromPositive = canvas.getImageData(50, 50, 20, 20);
		gl2d::ImageData fromNegative = canvas.getImageData(70, 70, -20, -20);
		bool ok = fromPositive.getWidth() == fromNegative.getWidth()
				&& fromPositive.getHeight() == fromNegative.getHeight()
				&& fromPositive.data == fromNegative.data;
		check("(x=70, y=70, w=-20, h=-20) reads the same rect as (50, 50, 20, 20)", ok);
	}

	std::printf("createImageData starts fully transparent:\n");
	{
		gl2d::ImageData blank = canvas.createImageData(8, 6);
		bool sizeOk = blank.getWidth() == 8 && blank.getHeight() == 6
				&& blank.data.size() == static_cast<std::size_t>(8 * 6 * 4);
		bool everyByteZero = true;
		for (std::uint8_t byte : blank.data) {
			if (byte != 0) {
				everyByteZero = false;
				break;
			}
		}
		check("size matches width*height*4", sizeOk);
		check("every byte is zero", everyByteZero);

		gl2d::ImageData negativeClamped = canvas.createImageData(-5, 4);
		check("a negative width is clamped to 0 rather than throwing", negativeClamped.getWidth() == 0
				&& negativeClamped.data.empty());
	}

	std::printf("putImageData's orientation matches the real framebuffer (no flip/mirror):\n");
	{
		gl2d::ImageData quadrants(20, 20);
		for (int y = 0; y < 20; ++y) {
			for (int x = 0; x < 20; ++x) {
				gl2d::Color color = (y < 10) ? ((x < 10) ? gl2d::Color(255, 0, 0) : gl2d::Color(0, 255, 0))
						: ((x < 10) ? gl2d::Color(0, 0, 255) : gl2d::Color(255, 255, 255));
				std::size_t i = (static_cast<std::size_t>(y) * 20 + x) * 4;
				quadrants.data[i + 0] = color.r;
				quadrants.data[i + 1] = color.g;
				quadrants.data[i + 2] = color.b;
				quadrants.data[i + 3] = color.a;
			}
		}

		window.clear(gl2d::Color(0, 0, 0));
		canvas.resetTransform();
		canvas.putImageData(quadrants, 50, 50);
		flush(window);
		pixelIs("top-left quadrant is red", 55, 55, h, 255, 0, 0);
		pixelIs("top-right quadrant is green", 65, 55, h, 0, 255, 0);
		pixelIs("bottom-left quadrant is blue", 55, 65, h, 0, 0, 255);
		pixelIs("bottom-right quadrant is white", 65, 65, h, 255, 255, 255);
	}

	std::printf("putImageData overwrites, ignoring globalAlpha and globalCompositeOperation:\n");
	{
		gl2d::ImageData stamp(10, 10);
		for (std::size_t i = 0; i < stamp.data.size(); i += 4) {
			stamp.data[i + 0] = 255;
			stamp.data[i + 1] = 0;
			stamp.data[i + 2] = 0;
			stamp.data[i + 3] = 255;
		}

		window.clear(gl2d::Color(20, 20, 20));
		canvas.resetTransform();
		canvas.setGlobalAlpha(0.25f);
		canvas.setGlobalCompositeOperation(gl2d::CompositeOperation::Multiply);
		canvas.putImageData(stamp, 90, 90);
		canvas.setGlobalAlpha(1.0f);
		canvas.setGlobalCompositeOperation(gl2d::CompositeOperation::SourceOver);
		flush(window);
		pixelIs("stamp lands at full opacity/color despite globalAlpha 0.25 + Multiply", 95, 95, h, 255, 0, 0);
	}

	std::printf("getImageData/putImageData ignore the canvas's current transform:\n");
	{
		window.clear(gl2d::Color(0, 0, 0));
		canvas.resetTransform();
		canvas.setFillColor(gl2d::Color(250, 250, 10));
		canvas.fillRect(20, 20, 20, 20);
		flush(window);

		canvas.save();
		canvas.translate(1000.0f, 1000.0f);
		canvas.rotate(0.7f);

		gl2d::ImageData captured = canvas.getImageData(25, 25, 1, 1);
		bool readOk = captured.data[0] == 250 && captured.data[1] == 250 && captured.data[2] == 10;
		check("getImageData under an active translate()/rotate() still reads raw device pixels", readOk);

		gl2d::ImageData magenta(4, 4);
		for (std::size_t i = 0; i < magenta.data.size(); i += 4) {
			magenta.data[i + 0] = 255;
			magenta.data[i + 1] = 0;
			magenta.data[i + 2] = 255;
			magenta.data[i + 3] = 255;
		}
		canvas.putImageData(magenta, 120, 120);
		canvas.restore();
		flush(window);
		pixelIs("putImageData under an active translate()/rotate() still writes raw device pixels", 122,
				122, h, 255, 0, 255);
	}

	std::printf("a rectangle straddling the render target's edge reads/clamps in-bounds only:\n");
	{
		window.clear(gl2d::Color(0, 0, 0));
		canvas.resetTransform();
		canvas.setFillColor(gl2d::Color(180, 90, 30));
		canvas.fillRect(w - 30, h - 30, 30, 30);
		flush(window);

		gl2d::ImageData captured = canvas.getImageData(w - 10, h - 10, 20, 20);
		bool inBoundsOk = captured.data[0] == 180 && captured.data[1] == 90 && captured.data[2] == 30
				&& captured.data[3] == 255;
		std::size_t outOfBoundsIndex = (static_cast<std::size_t>(19) * 20 + 19) * 4;
		bool outOfBoundsOk = captured.data[outOfBoundsIndex + 0] == 0
				&& captured.data[outOfBoundsIndex + 1] == 0 && captured.data[outOfBoundsIndex + 2] == 0
				&& captured.data[outOfBoundsIndex + 3] == 0;
		check("top-left corner of the request (in-bounds) matches the fill color", inBoundsOk);
		check("bottom-right corner of the request (past the window edge) reads transparent black",
				outOfBoundsOk);
	}

	std::printf("%d check(s) failed\n", fails);
	return fails == 0 ? 0 : 1;
}
