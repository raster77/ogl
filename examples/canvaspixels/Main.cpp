#include "gl2d/Gl2d.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>

/*
 * Demonstrates Canvas::createImageData/getImageData/putImageData -- raw RGBA pixel access on top
 * of everything canvasshapes/canvasfillrules/canvasui already cover.
 *
 * Two things, deliberately kept independent of each other:
 * - A checkerboard swatch, built once by hand into an ImageData (createImageData(64, 64) plus a
 *   plain loop over its own `.data`) and put onto the canvas every frame with putImageData() --
 *   no getImageData() involved at all, matching the real API's own createImageData/putImageData
 *   pair used without ever reading the canvas back.
 * - A color-inverting "loupe" that follows the mouse: each frame it getImageData()s a small square
 *   of whatever is already on screen there, flips every pixel's RGB (255 - channel, alpha left
 *   alone) directly in the returned ImageData's `.data`, and putImageData()s it right back at the
 *   same spot -- the classic "negative lens" demo, and a good round-trip check: a get() immediately
 *   followed by an unmodified put() at the same rect should be invisible, so any misalignment or
 *   flip in the read/write path would show up as a visibly shifted or mirrored square.
 *
 * The scene the loupe passes over is deliberately drawn under a save()/translate()/rotate()/scale()
 * block, and getImageData/putImageData still track the mouse pixel-for-pixel there: both are
 * documented to read/write raw device pixels of the render target, ignoring Canvas's current
 * transform (and the window's active View) entirely -- unlike every other Canvas method, which
 * reads its arguments through both. Toggle the loupe off (Space) to see the plain rotated scene.
 */

namespace {

using gl2d::Vec2;

constexpr int WINDOW_WIDTH = 900;
constexpr int WINDOW_HEIGHT = 640;

constexpr gl2d::Color BACKGROUND_COLOR(20, 20, 26);
constexpr gl2d::Color TITLE_COLOR(210, 210, 225);
constexpr gl2d::Color LABEL_COLOR(150, 150, 165);

constexpr int SWATCH_SIZE = 64;
constexpr int SWATCH_TILE = 8;
const Vec2 SWATCH_POSITION(40.0f, 500.0f);

constexpr int LOUPE_SIZE = 160;

/**
 * Fills an ImageData with a two-color checkerboard, SWATCH_TILE pixels per square -- the "build a
 * pixel buffer by hand" half of this example, independent of anything ever drawn on the canvas.
 */
gl2d::ImageData buildCheckerboardSwatch() {
	gl2d::ImageData swatch(SWATCH_SIZE, SWATCH_SIZE);
	for (int y = 0; y < SWATCH_SIZE; ++y) {
		for (int x = 0; x < SWATCH_SIZE; ++x) {
			bool even = ((x / SWATCH_TILE) + (y / SWATCH_TILE)) % 2 == 0;
			gl2d::Color color = even ? gl2d::Color(235, 200, 80) : gl2d::Color(60, 90, 160);

			std::size_t pixelIndex = (static_cast<std::size_t>(y) * SWATCH_SIZE + x) * 4;
			swatch.data[pixelIndex + 0] = color.r;
			swatch.data[pixelIndex + 1] = color.g;
			swatch.data[pixelIndex + 2] = color.b;
			swatch.data[pixelIndex + 3] = color.a;
		}
	}
	return swatch;
}

/**
 * Draws the rotated, scaled scene the loupe inspects -- a gradient panel, a solid circle and a
 * label -- all under one save()/translate()/rotate()/scale() block, so the loupe following the raw
 * mouse pixel is visibly *not* also rotating/scaling with it.
 */
void drawRotatedScene(gl2d::Canvas& canvas, const std::shared_ptr<gl2d::CanvasGradient>& gradient,
		float angleRadians) {
	canvas.save();
	canvas.translate(560.0f, 260.0f);
	canvas.rotate(angleRadians);
	canvas.scale(1.15f, 1.15f);

	canvas.setFillGradient(gradient);
	canvas.fillRect(-160.0f, -100.0f, 320.0f, 200.0f);

	/* setFillColor clears the gradient set above, matching Canvas's fillStyle being exactly one of
	 * a flat color/gradient/pattern at a time -- no need to clear it back explicitly first. */
	canvas.setFillColor(gl2d::Color(240, 240, 245));
	canvas.beginPath();
	canvas.arc(0.0f, 0.0f, 46.0f, 0.0f, 2.0f * gl2d::PI);
	canvas.fill();

	canvas.setFillColor(gl2d::Color(20, 20, 26));
	canvas.setTextAlign(gl2d::TextAlign::Center);
	canvas.setTextBaseline(gl2d::TextBaseline::Middle);
	canvas.setCharacterSize(14.0f);
	canvas.fillText("rotate() + scale()", 0.0f, 86.0f);

	canvas.restore();
}

} /* namespace */

int main() {
	gl2d::WindowProps windowProps("gl2d canvas pixels", WINDOW_WIDTH, WINDOW_HEIGHT);
	gl2d::RenderWindow window(windowProps);
	gl2d::Canvas canvas(window);

	auto font = std::make_shared<gl2d::Font>("assets/Roboto-Regular.ttf");
	canvas.setFont(font);

	auto gradient = canvas.createLinearGradient(-160.0f, 0.0f, 160.0f, 0.0f);
	gradient->addColorStop(0.0f, gl2d::Color(80, 160, 220));
	gradient->addColorStop(1.0f, gl2d::Color(220, 90, 160));

	/* Built once: putImageData() below just re-blits the same bytes every frame, no per-frame cost
	 * beyond the blit itself. */
	const gl2d::ImageData checkerboardSwatch = buildCheckerboardSwatch();

	bool loupeEnabled = true;
	float sceneAngle = 0.0f;

	while (!window.shouldClose()) {
		Vec2 mouse = gl2d::Mouse::getPosition(window);

		while (std::optional<gl2d::Event> event = window.pollEvent()) {
			if (event->is<gl2d::Event::Closed>()) {
				window.close();
			} else if (const auto* key = event->getIf<gl2d::Event::KeyPressed>()) {
				if (key->code == gl2d::Keyboard::Key::Escape) {
					window.close();
				} else if (key->code == gl2d::Keyboard::Key::Space) {
					loupeEnabled = !loupeEnabled;
				}
			}
		}

		sceneAngle += 0.006f;

		window.clear(BACKGROUND_COLOR);
		canvas.resetTransform();

		canvas.setCharacterSize(24.0f);
		canvas.setFillColor(TITLE_COLOR);
		canvas.fillText("Canvas pixels -- createImageData / getImageData / putImageData", 30.0f, 36.0f);

		canvas.setCharacterSize(15.0f);
		canvas.setFillColor(LABEL_COLOR);
		canvas.fillText("Space: toggle the inverting loupe -- it tracks raw screen pixels under the "
				"mouse, ignoring the panel's own rotate()/scale()",
				30.0f, 68.0f);

		drawRotatedScene(canvas, gradient, sceneAngle);

		/* putImageData() alone: a checkerboard built entirely by hand, with no getImageData() call
		 * anywhere in this example -- createImageData()'s pixels are the only source. */
		canvas.putImageData(checkerboardSwatch, static_cast<int>(SWATCH_POSITION.x),
				static_cast<int>(SWATCH_POSITION.y));
		canvas.resetTransform();
		canvas.setFillColor(LABEL_COLOR);
		canvas.setCharacterSize(14.0f);
		canvas.fillText("createImageData() + putImageData()", SWATCH_POSITION.x,
				SWATCH_POSITION.y + SWATCH_SIZE + 20.0f);

		/* The inverting loupe: getImageData() reads whatever the drawing above just put on screen,
		 * inverted in place, then putImageData() writes it straight back -- both in raw device
		 * pixels, clamped fully inside the window so the round trip never touches an edge. */
		if (loupeEnabled) {
			int half = LOUPE_SIZE / 2;
			int loupeX = std::clamp(static_cast<int>(mouse.x) - half, 0, WINDOW_WIDTH - LOUPE_SIZE);
			int loupeY = std::clamp(static_cast<int>(mouse.y) - half, 0, WINDOW_HEIGHT - LOUPE_SIZE);

			gl2d::ImageData captured = canvas.getImageData(loupeX, loupeY, LOUPE_SIZE, LOUPE_SIZE);
			for (std::size_t i = 0; i < captured.data.size(); i += 4) {
				captured.data[i + 0] = static_cast<uint8_t>(255 - captured.data[i + 0]);
				captured.data[i + 1] = static_cast<uint8_t>(255 - captured.data[i + 1]);
				captured.data[i + 2] = static_cast<uint8_t>(255 - captured.data[i + 2]);
			}
			canvas.putImageData(captured, loupeX, loupeY);

			canvas.resetTransform();
			canvas.setStrokeColor(gl2d::Color(240, 240, 245));
			canvas.setLineWidth(2.0f);
			canvas.strokeRect(static_cast<float>(loupeX), static_cast<float>(loupeY),
					static_cast<float>(LOUPE_SIZE), static_cast<float>(LOUPE_SIZE));
		}

		window.display();
	}

	return 0;
}
