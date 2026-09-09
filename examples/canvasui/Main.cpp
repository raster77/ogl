#include "gl2d/Gl2d.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#include <optional>
#include <string>
#include <vector>

/*
 * Demonstrates the three pieces a small UI toolkit built on Canvas actually needs, on top of what
 * canvasshapes/canvasfillrules/canvasshadowclip already cover: hit-testing (isPointInPath/
 * isPointInStroke), exact clipping (clip(), now stencil-backed rather than bounding-box-only -- see
 * canvasshadowclip for the same fix shown in isolation), and Path2D as a shape built once and reused
 * across draws and hit-tests rather than retraced every frame through Canvas's own current path.
 *
 * Three widgets:
 * - A row of buttons: one reusable Path2D (a rounded rect) is fill()'d/stroke()'d at each button's
 *   own translated position, and isPointInPath(path, mouseX, mouseY) -- read through that same
 *   translation -- drives hover/press state and click detection. No per-button geometry is rebuilt.
 * - A scrollable panel with rounded corners: its content (more rows than fit) is clip()'d to a
 *   reusable rounded-rect Path2D. Before clip() was exact this would have leaked content past the
 *   corners the same way canvasshadowclip's circle panel used to -- here it's a rounded rectangle
 *   specifically because that is the shape an exact clip actually matters for in a real UI (a plain
 *   rect() clip was already pixel-exact even under the old bounding-box approximation). Its top/bottom
 *   scroll indicators (unicode triangles) demonstrate loading a second Font purely for icon glyphs
 *   alongside the text font, switched in and out via canvas.setFont() -- see the comment where
 *   iconFont is loaded, below.
 * - A slider: a circular handle hit-tested with isPointInPath, and its track hit-tested with
 *   isPointInStroke so a click anywhere on the line (not just exactly on the handle) jumps the value
 *   there, the standard slider idiom.
 */

namespace {

using gl2d::Vec2;

constexpr int WINDOW_WIDTH = 900;
constexpr int WINDOW_HEIGHT = 640;

constexpr gl2d::Color BACKGROUND_COLOR(24, 24, 30);
constexpr gl2d::Color TITLE_COLOR(210, 210, 225);
constexpr gl2d::Color LABEL_COLOR(150, 150, 165);

constexpr gl2d::Color BUTTON_FILL(60, 66, 84);
constexpr gl2d::Color BUTTON_FILL_HOVER(76, 84, 108);
constexpr gl2d::Color BUTTON_FILL_PRESSED(46, 120, 200);
constexpr gl2d::Color BUTTON_OUTLINE(110, 118, 140);
constexpr gl2d::Color BUTTON_TEXT(230, 230, 240);

constexpr gl2d::Color PANEL_BACKGROUND(32, 34, 42);
constexpr gl2d::Color PANEL_OUTLINE(90, 96, 115);
constexpr gl2d::Color ROW_COLOR_A(52, 90, 120);
constexpr gl2d::Color ROW_COLOR_B(50, 110, 95);

constexpr gl2d::Color TRACK_COLOR(90, 96, 115);
constexpr gl2d::Color HANDLE_FILL(46, 160, 220);
constexpr gl2d::Color HANDLE_FILL_DRAGGING(255, 190, 60);
constexpr gl2d::Color HANDLE_OUTLINE(230, 230, 240);

/**
 * One reusable button shape (a rounded rect at the local origin) fill()'d/stroke()'d/hit-tested at
 * as many positions as there are buttons, via Canvas's Path2D-taking overloads -- see this file's
 * top-of-file documentation.
 */
struct ButtonBar {
	gl2d::Path2D shape;
	std::vector<std::string> labels;
	Vec2 origin;
	float width;
	float height;
	float spacing;
	int pressedIndex = -1;

	Vec2 buttonPosition(int index) const {
		return Vec2(origin.x + static_cast<float>(index) * (width + spacing), origin.y);
	}
};

bool pointInButton(gl2d::Canvas& canvas, const gl2d::Path2D& shape, Vec2 buttonPos, Vec2 point) {
	canvas.save();
	canvas.resetTransform();
	canvas.translate(buttonPos.x, buttonPos.y);
	bool inside = canvas.isPointInPath(shape, point.x, point.y);
	canvas.restore();
	return inside;
}

} /* namespace */

int main() {
	gl2d::WindowProps windowProps("gl2d canvas UI", WINDOW_WIDTH, WINDOW_HEIGHT);
	gl2d::RenderWindow window(windowProps);
	gl2d::Canvas canvas(window);

	auto font = std::make_shared<gl2d::Font>("assets/Roboto-Regular.ttf");
	/* A second Font loaded in parallel with the text font, both alive for the whole run: Roboto has
	 * no outline for most of Font::EXTRA_CODEPOINTS' icons (see tests/FontExtraGlyphs.cpp), so the
	 * scroll indicators below switch to this one via canvas.setFont() just for their fillText call,
	 * then let canvas.restore() switch back -- Canvas::State carries font as part of the saved
	 * style, the same as fillColor/textAlign/characterSize below. */
	auto iconFont = std::make_shared<gl2d::Font>("assets/dejavu-sans.condensed.ttf");
	canvas.setFont(font);

	/* Button bar: one shared Path2D, three positions. */
	ButtonBar buttons;
	buttons.shape.roundRect(0.0f, 0.0f, 150.0f, 48.0f, 12.0f);
	buttons.labels = { "Play", "Pause", "Stop" };
	buttons.origin = Vec2(60.0f, 90.0f);
	buttons.width = 150.0f;
	buttons.height = 48.0f;
	buttons.spacing = 24.0f;
	int clickCount = 0;
	int lastClickedButton = -1;

	/* Scroll panel: one shared rounded-rect Path2D, used both to fill the panel's own background and
	 * to clip() its scrolling content -- the same shape serves both jobs, matching how a real UI
	 * toolkit would reuse a panel's outline as its own clip region. */
	gl2d::Path2D panelShape;
	const Vec2 panelPos(60.0f, 190.0f);
	const float panelWidth = 320.0f;
	const float panelHeight = 340.0f;
	const float panelRadius = 24.0f;
	panelShape.roundRect(0.0f, 0.0f, panelWidth, panelHeight, panelRadius);

	const int rowCount = 14;
	const float rowHeight = 42.0f;
	const float rowGap = 6.0f;
	const float contentHeight = static_cast<float>(rowCount) * (rowHeight + rowGap);
	const float maxScroll = std::max(0.0f, contentHeight - panelHeight);
	float scrollOffset = 0.0f;

	/* Slider: a straight-line Path2D for the track (hit-tested with isPointInStroke) and a circular
	 * Path2D for the handle (hit-tested with isPointInPath), both reused every frame. */
	gl2d::Path2D trackShape;
	const Vec2 trackPos(460.0f, 220.0f);
	const float trackWidth = 380.0f;
	trackShape.moveTo(0.0f, 0.0f);
	trackShape.lineTo(trackWidth, 0.0f);

	gl2d::Path2D handleShape;
	const float handleRadius = 14.0f;
	handleShape.arc(0.0f, 0.0f, handleRadius, 0.0f, 2.0f * gl2d::PI);

	float sliderValue = 0.35f;
	bool draggingHandle = false;

	while (!window.shouldClose()) {
		Vec2 mouse = gl2d::Mouse::getPosition(window);

		while (std::optional<gl2d::Event> event = window.pollEvent()) {
			if (event->is<gl2d::Event::Closed>()) {
				window.close();
			} else if (const auto* key = event->getIf<gl2d::Event::KeyPressed>()) {
				if (key->code == gl2d::Keyboard::Key::Escape) {
					window.close();
				}
			} else if (const auto* pressed = event->getIf<gl2d::Event::MouseButtonPressed>()) {
				if (pressed->button == gl2d::Mouse::Button::Left) {
					for (int i = 0; i < static_cast<int>(buttons.labels.size()); ++i) {
						if (pointInButton(canvas, buttons.shape, buttons.buttonPosition(i), mouse)) {
							buttons.pressedIndex = i;
						}
					}

					canvas.save();
					canvas.resetTransform();
					canvas.translate(trackPos.x + sliderValue * trackWidth, trackPos.y);
					bool onHandle = canvas.isPointInPath(handleShape, mouse.x, mouse.y);
					canvas.restore();

					if (onHandle) {
						draggingHandle = true;
					} else {
						canvas.save();
						canvas.resetTransform();
						canvas.translate(trackPos.x, trackPos.y);
						canvas.setLineWidth(16.0f);
						bool onTrack = canvas.isPointInStroke(trackShape, mouse.x, mouse.y);
						canvas.restore();

						if (onTrack) {
							sliderValue = std::clamp((mouse.x - trackPos.x) / trackWidth, 0.0f, 1.0f);
						}
					}
				}
			} else if (const auto* released = event->getIf<gl2d::Event::MouseButtonReleased>()) {
				if (released->button == gl2d::Mouse::Button::Left) {
					if (buttons.pressedIndex >= 0
							&& pointInButton(canvas, buttons.shape,
									buttons.buttonPosition(buttons.pressedIndex), mouse)) {
						++clickCount;
						lastClickedButton = buttons.pressedIndex;
					}
					buttons.pressedIndex = -1;
					draggingHandle = false;
				}
			} else if (const auto* wheel = event->getIf<gl2d::Event::MouseWheelScrolled>()) {
				canvas.save();
				canvas.resetTransform();
				canvas.translate(panelPos.x, panelPos.y);
				bool overPanel = canvas.isPointInPath(panelShape, wheel->position.x, wheel->position.y);
				canvas.restore();

				if (overPanel) {
					scrollOffset = std::clamp(scrollOffset - wheel->deltaY * 24.0f, 0.0f, maxScroll);
				}
			}
		}

		if (draggingHandle) {
			sliderValue = std::clamp((mouse.x - trackPos.x) / trackWidth, 0.0f, 1.0f);
		}

		window.clear(BACKGROUND_COLOR);
		canvas.resetTransform();

		canvas.setCharacterSize(24.0f);
		canvas.setFillColor(TITLE_COLOR);
		canvas.fillText("Canvas UI -- isPointInPath / isPointInStroke / exact clip() / Path2D", 30.0f,
				36.0f);

		/* Buttons: fill/stroke/hit-test all read the same Path2D, just translated. */
		for (int i = 0; i < static_cast<int>(buttons.labels.size()); ++i) {
			Vec2 pos = buttons.buttonPosition(i);
			bool hovered = pointInButton(canvas, buttons.shape, pos, mouse);
			bool pressed = hovered && buttons.pressedIndex == i;

			canvas.save();
			canvas.translate(pos.x, pos.y);
			canvas.setFillColor(pressed ? BUTTON_FILL_PRESSED : hovered ? BUTTON_FILL_HOVER : BUTTON_FILL);
			canvas.fill(buttons.shape);
			canvas.setStrokeColor(BUTTON_OUTLINE);
			canvas.setLineWidth(2.0f);
			canvas.stroke(buttons.shape);

			canvas.setTextAlign(gl2d::TextAlign::Center);
			canvas.setTextBaseline(gl2d::TextBaseline::Middle);
			canvas.setCharacterSize(18.0f);
			canvas.setFillColor(BUTTON_TEXT);
			canvas.fillText(buttons.labels[static_cast<std::size_t>(i)], buttons.width * 0.5f,
					buttons.height * 0.5f);
			canvas.restore();
		}

		canvas.resetTransform();
		canvas.setTextAlign(gl2d::TextAlign::Left);
		canvas.setTextBaseline(gl2d::TextBaseline::Alphabetic);
		canvas.setCharacterSize(15.0f);
		canvas.setFillColor(LABEL_COLOR);
		if (lastClickedButton >= 0) {
			char clickLabel[96];
			std::snprintf(clickLabel, sizeof(clickLabel), "last click: %s (%d total)",
					buttons.labels[static_cast<std::size_t>(lastClickedButton)].c_str(), clickCount);
			canvas.fillText(clickLabel, buttons.origin.x, buttons.origin.y + buttons.height + 26.0f);
		} else {
			canvas.fillText("click a button above", buttons.origin.x,
					buttons.origin.y + buttons.height + 26.0f);
		}

		/* Scroll panel: background and rows are clip()'d to the same rounded-rect Path2D the panel
		 * itself is outlined with, so the rows' square corners never show past the panel's rounded
		 * ones -- exactly the gap a bounding-box-only clip() used to leave open. */
		canvas.save();
		canvas.translate(panelPos.x, panelPos.y);
		canvas.setFillColor(PANEL_BACKGROUND);
		canvas.fill(panelShape);
		canvas.save();
		canvas.clip(panelShape);
		float y = -scrollOffset;
		for (int row = 0; row < rowCount; ++row) {
			canvas.setFillColor(row % 2 == 0 ? ROW_COLOR_A : ROW_COLOR_B);
			canvas.fillRect(14.0f, y, panelWidth - 28.0f, rowHeight);
			canvas.setFillColor(BUTTON_TEXT);
			canvas.setCharacterSize(16.0f);
			canvas.setTextBaseline(gl2d::TextBaseline::Middle);
			char rowLabel[32];
			std::snprintf(rowLabel, sizeof(rowLabel), "Item %d", row + 1);
			canvas.fillText(rowLabel, 26.0f, y + rowHeight * 0.5f);
			y += rowHeight + rowGap;
		}
		canvas.restore();
		canvas.setStrokeColor(PANEL_OUTLINE);
		canvas.setLineWidth(2.0f);
		canvas.stroke(panelShape);

		/* Scroll indicators: drawn over the panel outline, outside the clipped/scrolled content, so
		 * they stay put regardless of scrollOffset. Only shown on the side there's still something to
		 * scroll to -- both hidden once the panel shows everything. */
		canvas.save();
		canvas.setFont(iconFont);
		canvas.setFillColor(LABEL_COLOR);
		canvas.setCharacterSize(16.0f);
		canvas.setTextAlign(gl2d::TextAlign::Center);
		canvas.setTextBaseline(gl2d::TextBaseline::Middle);
		if (scrollOffset > 0.0f) {
			canvas.fillText("▲", panelWidth * 0.5f, 16.0f);
		}
		if (scrollOffset < maxScroll) {
			canvas.fillText("▼", panelWidth * 0.5f, panelHeight - 16.0f);
		}
		canvas.restore();

		canvas.restore();

		canvas.resetTransform();
		canvas.setFillColor(LABEL_COLOR);
		canvas.setCharacterSize(15.0f);
		canvas.fillText("rounded panel -- clip() masks the corners exactly (mouse wheel to scroll)",
				panelPos.x, panelPos.y + panelHeight + 26.0f);

		/* Slider: track hit-tested with isPointInStroke, handle with isPointInPath. */
		canvas.resetTransform();
		canvas.translate(trackPos.x, trackPos.y);
		canvas.setStrokeColor(TRACK_COLOR);
		canvas.setLineWidth(6.0f);
		canvas.stroke(trackShape);

		float handleX = trackPos.x + sliderValue * trackWidth;
		bool handleHovered = false;
		{
			canvas.resetTransform();
			canvas.translate(handleX, trackPos.y);
			handleHovered = canvas.isPointInPath(handleShape, mouse.x, mouse.y);
			canvas.setFillColor(draggingHandle ? HANDLE_FILL_DRAGGING
					: handleHovered ? BUTTON_FILL_HOVER : HANDLE_FILL);
			canvas.fill(handleShape);
			canvas.setStrokeColor(HANDLE_OUTLINE);
			canvas.setLineWidth(2.0f);
			canvas.stroke(handleShape);
		}

		canvas.resetTransform();
		char valueLabel[32];
		std::snprintf(valueLabel, sizeof(valueLabel), "value: %.2f", static_cast<double>(sliderValue));
		canvas.setFillColor(LABEL_COLOR);
		canvas.setCharacterSize(15.0f);
		canvas.fillText(valueLabel, trackPos.x, trackPos.y + 40.0f);
		canvas.fillText("drag the handle, or click anywhere on the track", trackPos.x,
				trackPos.y + 62.0f);

		window.display();
	}

	return 0;
}
