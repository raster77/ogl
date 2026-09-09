#include "gl2d/Gl2d.hpp"

#include <algorithm>
#include <cstddef>
#include <optional>

/*
 * A small paint app, exercising most of Canvas's surface: fillRect/strokeRect/clearRect, a path
 * (moveTo/lineTo/stroke for freehand strokes, arc/fill for stamps), and the save/translate/rotate/
 * restore transform stack (the HUD's spinner). Left-drag paints with the selected color and brush
 * size; right-click stamps a filled circle; 1-5 pick a color; '['/']' shrink/grow the brush; C
 * clears the canvas.
 *
 * Unlike every other example, the painted strokes must survive across frames rather than being
 * redrawn from scratch each one -- the whole point of a persistent canvas. Simply skipping
 * window.clear() in the main loop doesn't get there: the window is double-buffered, so a stroke
 * drawn into this frame's back buffer would vanish two frames later when that same buffer comes
 * back around still holding what it had *before* the stroke. Instead, strokes accumulate into an
 * off-screen RenderTexture (paintLayer) exactly when the input that produced them arrives, and
 * every frame redraws the *whole* picture from scratch: the window is cleared, paintLayer's texture
 * is drawn full-size as an ordinary Sprite, and the HUD is painted on top with Canvas again -- so
 * every displayed frame is fully reconstructed from state that does persist, and no buffer is ever
 * one frame behind another.
 */

namespace {

constexpr int WINDOW_WIDTH = 1280;
constexpr int WINDOW_HEIGHT = 720;
constexpr int HUD_HEIGHT = 72;

constexpr float SWATCH_SIZE = 34.0f;
constexpr float SWATCH_SPACING = 14.0f;
constexpr float SWATCH_MARGIN = 20.0f;
constexpr float SWATCH_OUTLINE_WIDTH = 4.0f;

constexpr float MIN_BRUSH_WIDTH = 2.0f;
constexpr float MAX_BRUSH_WIDTH = 40.0f;
constexpr float DEFAULT_BRUSH_WIDTH = 6.0f;
constexpr float BRUSH_STEP = 2.0f;
constexpr float STAMP_RADIUS_FACTOR = 1.5f;

constexpr float SPINNER_SIZE = 26.0f;
constexpr float SPINNER_SPEED_RADIANS = 1.4f;

constexpr gl2d::Color WINDOW_BACKGROUND(10, 10, 14);
constexpr gl2d::Color CANVAS_BACKGROUND(235, 231, 222);
constexpr gl2d::Color HUD_BACKGROUND(24, 24, 30);
constexpr gl2d::Color HUD_ACCENT(150, 150, 165);

constexpr gl2d::Color PALETTE[] = {
	gl2d::Color(224, 64, 64),
	gl2d::Color(64, 170, 224),
	gl2d::Color(72, 196, 118),
	gl2d::Color(230, 190, 60),
	gl2d::Color(28, 28, 36),
};
constexpr std::size_t PALETTE_SIZE = sizeof(PALETTE) / sizeof(PALETTE[0]);

constexpr gl2d::Keyboard::Key PALETTE_KEYS[PALETTE_SIZE] = {
	gl2d::Keyboard::Key::Num1, gl2d::Keyboard::Key::Num2, gl2d::Keyboard::Key::Num3,
	gl2d::Keyboard::Key::Num4, gl2d::Keyboard::Key::Num5,
};

/**
 * Redraws the HUD strip onto whatever render target is currently active (the window, once per
 * frame): a swatch per palette color with the selected one ringed via strokeRect, a filled circle
 * (arc + fill) previewing the current brush size, and a square that spins in place via
 * save/translate/rotate/restore -- proving the transform stack applies live rather than once.
 */
void drawHud(gl2d::Canvas& canvas, std::size_t selectedColor, float brushWidth, float spinnerAngle) {
	canvas.setFillColor(HUD_BACKGROUND);
	canvas.fillRect(0.0f, 0.0f, static_cast<float>(WINDOW_WIDTH), static_cast<float>(HUD_HEIGHT));

	float x = SWATCH_MARGIN;
	float y = (static_cast<float>(HUD_HEIGHT) - SWATCH_SIZE) * 0.5f;
	for (std::size_t i = 0; i < PALETTE_SIZE; ++i) {
		canvas.setFillColor(PALETTE[i]);
		canvas.fillRect(x, y, SWATCH_SIZE, SWATCH_SIZE);
		if (i == selectedColor) {
			canvas.setStrokeColor(gl2d::Color::WHITE);
			canvas.setLineWidth(SWATCH_OUTLINE_WIDTH);
			canvas.strokeRect(x, y, SWATCH_SIZE, SWATCH_SIZE);
		}
		x += SWATCH_SIZE + SWATCH_SPACING;
	}

	float previewX = x + SWATCH_SIZE * 0.5f + SWATCH_SPACING;
	canvas.setFillColor(gl2d::Color::WHITE);
	canvas.beginPath();
	canvas.arc(previewX, static_cast<float>(HUD_HEIGHT) * 0.5f, brushWidth * 0.5f, 0.0f, 2.0f * gl2d::PI);
	canvas.fill();

	float spinnerX = static_cast<float>(WINDOW_WIDTH) - SWATCH_MARGIN - SPINNER_SIZE * 0.5f;
	canvas.save();
	canvas.translate(spinnerX, static_cast<float>(HUD_HEIGHT) * 0.5f);
	canvas.rotate(spinnerAngle);
	canvas.setFillColor(HUD_ACCENT);
	canvas.fillRect(-SPINNER_SIZE * 0.5f, -SPINNER_SIZE * 0.5f, SPINNER_SIZE, SPINNER_SIZE);
	canvas.restore();
}

/**
 * Returns the palette index whose HUD swatch contains windowPosition, or std::nullopt if it falls
 * outside every swatch -- kept in step with drawHud's swatch layout (same origin, size, spacing).
 */
std::optional<std::size_t> hitTestSwatch(gl2d::Vec2 windowPosition) {
	float x = SWATCH_MARGIN;
	float y = (static_cast<float>(HUD_HEIGHT) - SWATCH_SIZE) * 0.5f;
	for (std::size_t i = 0; i < PALETTE_SIZE; ++i) {
		if (windowPosition.x >= x && windowPosition.x <= x + SWATCH_SIZE && windowPosition.y >= y
				&& windowPosition.y <= y + SWATCH_SIZE) {
			return i;
		}
		x += SWATCH_SIZE + SWATCH_SPACING;
	}
	return std::nullopt;
}

} /* namespace */

int main() {
	gl2d::WindowProps windowProps("gl2d canvas", WINDOW_WIDTH, WINDOW_HEIGHT);
	gl2d::RenderWindow window(windowProps);

	gl2d::RenderTexture paintLayer(static_cast<uint32_t>(WINDOW_WIDTH),
			static_cast<uint32_t>(WINDOW_HEIGHT - HUD_HEIGHT));
	gl2d::Sprite paintSprite(paintLayer.getTexture());
	paintSprite.setPosition(gl2d::Vec2(0.0f, static_cast<float>(HUD_HEIGHT)));

	gl2d::Canvas canvas(window);

	window.clear(paintLayer, CANVAS_BACKGROUND);
	window.display(paintLayer);

	std::size_t selectedColor = 0;
	float brushWidth = DEFAULT_BRUSH_WIDTH;
	bool drawing = false;
	gl2d::Vec2 lastPosition;
	float spinnerAngle = 0.0f;

	gl2d::Clock frameClock;

	while (!window.shouldClose()) {
		while (std::optional<gl2d::Event> event = window.pollEvent()) {
			if (event->is<gl2d::Event::Closed>()) {
				window.close();
			} else if (const auto* key = event->getIf<gl2d::Event::KeyPressed>()) {
				if (key->code == gl2d::Keyboard::Key::Escape) {
					window.close();
				} else if (key->code == gl2d::Keyboard::Key::C) {
					window.clear(paintLayer, CANVAS_BACKGROUND);
					window.display(paintLayer);
				} else if (key->code == gl2d::Keyboard::Key::LBracket) {
					brushWidth = std::max(MIN_BRUSH_WIDTH, brushWidth - BRUSH_STEP);
				} else if (key->code == gl2d::Keyboard::Key::RBracket) {
					brushWidth = std::min(MAX_BRUSH_WIDTH, brushWidth + BRUSH_STEP);
				} else {
					for (std::size_t i = 0; i < PALETTE_SIZE; ++i) {
						if (key->code == PALETTE_KEYS[i]) {
							selectedColor = i;
						}
					}
				}
			} else if (const auto* pressed = event->getIf<gl2d::Event::MouseButtonPressed>()) {
				gl2d::Vec2 local(pressed->position.x, pressed->position.y - static_cast<float>(HUD_HEIGHT));
				if (local.y < 0.0f) {
					/* Click landed in the HUD strip -- nothing to paint, but it may hit a swatch. */
					if (pressed->button == gl2d::Mouse::Button::Left) {
						if (std::optional<std::size_t> swatch = hitTestSwatch(pressed->position)) {
							selectedColor = *swatch;
						}
					}
				} else if (pressed->button == gl2d::Mouse::Button::Left) {
					drawing = true;
					lastPosition = local;
				} else if (pressed->button == gl2d::Mouse::Button::Right) {
					window.setRenderTarget(paintLayer);
					canvas.setFillColor(PALETTE[selectedColor]);
					canvas.beginPath();
					canvas.arc(local.x, local.y, brushWidth * STAMP_RADIUS_FACTOR, 0.0f, 2.0f * gl2d::PI);
					canvas.fill();
					window.display(paintLayer);
				}
			} else if (const auto* released = event->getIf<gl2d::Event::MouseButtonReleased>()) {
				if (released->button == gl2d::Mouse::Button::Left) {
					drawing = false;
				}
			} else if (const auto* moved = event->getIf<gl2d::Event::MouseMoved>()) {
				gl2d::Vec2 local(moved->position.x, moved->position.y - static_cast<float>(HUD_HEIGHT));
				if (drawing && local.y >= 0.0f) {
					window.setRenderTarget(paintLayer);
					canvas.setStrokeColor(PALETTE[selectedColor]);
					canvas.setLineWidth(brushWidth);
					canvas.beginPath();
					canvas.moveTo(lastPosition.x, lastPosition.y);
					canvas.lineTo(local.x, local.y);
					canvas.stroke();
					window.display(paintLayer);
				}
				lastPosition = local;
			}
		}

		spinnerAngle += frameClock.restart().asSeconds() * SPINNER_SPEED_RADIANS;

		window.clear(WINDOW_BACKGROUND);
		window.draw(paintSprite);
		drawHud(canvas, selectedColor, brushWidth, spinnerAngle);
		window.display();
	}

	return 0;
}
