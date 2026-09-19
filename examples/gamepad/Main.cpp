#include "gl2d/Gl2d.hpp"

#include <array>
#include <cmath>
#include <cstdio>
#include <optional>
#include <string>

/*
 * Demonstrates gl2d::Gamepad and Event::GamepadConnected/GamepadDisconnected: the first mapped
 * gamepad GLFW finds (Gamepad::isConnected scanned over 0..Gamepad::COUNT-1) drives a live
 * readout -- a 5x3 grid lighting up every currently held button, two stick visualizers and two
 * trigger bars -- plus a one-line "last input" readout that only changes on a rising edge (a
 * button going from released to pressed, or an axis crossing its deadzone) instead of every
 * frame, so it reads as an event log rather than a wall of scrolling numbers.
 *
 * Runs with no controller plugged in -- the grid/sticks/bars just stay at rest and the status
 * line says so -- and updates live if one is connected or disconnected while the window is open,
 * through the two events above rather than polling Gamepad::isConnected for a change every frame.
 */

namespace {

constexpr float WINDOW_WIDTH = 900.0f;
constexpr float WINDOW_HEIGHT = 620.0f;

struct ButtonSlot {
	gl2d::Gamepad::Button button;
	const char* label;
};

const std::array<ButtonSlot, 15> BUTTONS = { {
	{ gl2d::Gamepad::Button::A, "A" },
	{ gl2d::Gamepad::Button::B, "B" },
	{ gl2d::Gamepad::Button::X, "X" },
	{ gl2d::Gamepad::Button::Y, "Y" },
	{ gl2d::Gamepad::Button::LeftBumper, "LB" },
	{ gl2d::Gamepad::Button::RightBumper, "RB" },
	{ gl2d::Gamepad::Button::Back, "Back" },
	{ gl2d::Gamepad::Button::Start, "Start" },
	{ gl2d::Gamepad::Button::Guide, "Guide" },
	{ gl2d::Gamepad::Button::LeftThumb, "L3" },
	{ gl2d::Gamepad::Button::RightThumb, "R3" },
	{ gl2d::Gamepad::Button::DPadUp, "D-Up" },
	{ gl2d::Gamepad::Button::DPadRight, "D-Right" },
	{ gl2d::Gamepad::Button::DPadDown, "D-Down" },
	{ gl2d::Gamepad::Button::DPadLeft, "D-Left" },
} };

constexpr int GRID_COLUMNS = 5;
constexpr gl2d::Vec2 GRID_ORIGIN(30.0f, 110.0f);
constexpr gl2d::Vec2 CELL_SIZE(150.0f, 40.0f);
constexpr gl2d::Vec2 CELL_GAP(10.0f, 10.0f);

const gl2d::Color CELL_COLOR_IDLE(40, 40, 48);
const gl2d::Color CELL_COLOR_PRESSED(80, 200, 120);

struct AxisSlot {
	gl2d::Gamepad::Axis axis;
	const char* label;
	bool isTrigger;
};

const std::array<AxisSlot, 6> AXES = { {
	{ gl2d::Gamepad::Axis::LeftX, "LeftX", false },
	{ gl2d::Gamepad::Axis::LeftY, "LeftY", false },
	{ gl2d::Gamepad::Axis::RightX, "RightX", false },
	{ gl2d::Gamepad::Axis::RightY, "RightY", false },
	{ gl2d::Gamepad::Axis::LeftTrigger, "LeftTrigger", true },
	{ gl2d::Gamepad::Axis::RightTrigger, "RightTrigger", true },
} };

constexpr float STICK_DEADZONE = 0.2f;
constexpr float TRIGGER_ACTIVE_THRESHOLD = -0.5f;

constexpr float STICK_RADIUS = 70.0f;
constexpr float STICK_DOT_RADIUS = 12.0f;
constexpr gl2d::Vec2 LEFT_STICK_CENTER(150.0f, 400.0f);
constexpr gl2d::Vec2 RIGHT_STICK_CENTER(350.0f, 400.0f);

constexpr float TRIGGER_WIDTH = 60.0f;
constexpr float TRIGGER_HEIGHT = 180.0f;
constexpr float TRIGGER_TOP = 290.0f;
constexpr float LEFT_TRIGGER_X = 500.0f;
constexpr float RIGHT_TRIGGER_X = 600.0f;

/**
 * Top-left corner of a button grid cell, in a fixed 5-column layout matching BUTTONS' order.
 */
gl2d::Vec2 cellPosition(std::size_t index) {
	float col = static_cast<float>(index % GRID_COLUMNS);
	float row = static_cast<float>(index / GRID_COLUMNS);
	return GRID_ORIGIN + gl2d::Vec2((CELL_SIZE.x + CELL_GAP.x) * col, (CELL_SIZE.y + CELL_GAP.y) * row);
}

/**
 * Scales a stick reading down to unit length if it overshoots it -- two independent axes each
 * already clamped to [-1, 1] can combine to a diagonal past length 1, which would draw the dot
 * outside the ring that is meant to bound it.
 */
gl2d::Vec2 clampToUnitLength(const gl2d::Vec2& v) {
	float lengthSquared = v.x * v.x + v.y * v.y;
	if (lengthSquared > 1.0f) {
		float scale = 1.0f / std::sqrt(lengthSquared);
		return v * scale;
	}
	return v;
}

/**
 * Finds the first gamepad slot GLFW recognizes under its standardized mapping -- this example
 * only ever drives one gamepad, the first one found.
 */
std::optional<unsigned int> findConnectedGamepad() {
	for (unsigned int id = 0; id < gl2d::Gamepad::COUNT; ++id) {
		if (gl2d::Gamepad::isConnected(id)) {
			return id;
		}
	}
	return std::nullopt;
}

} /* namespace */

int main() {
	gl2d::WindowProps windowProps("gl2d gamepad", static_cast<int>(WINDOW_WIDTH), static_cast<int>(WINDOW_HEIGHT));
	gl2d::RenderWindow window(windowProps);

	auto font = std::make_shared<gl2d::Font>("assets/Roboto-Regular.ttf");

	gl2d::Text header(font, "gl2d gamepad", 32.0f);
	header.setPosition(gl2d::Vec2(30.0f, 20.0f));

	gl2d::Text status(font, "", 18.0f);
	status.setPosition(gl2d::Vec2(30.0f, 70.0f));
	status.setColor(gl2d::Color(190, 190, 200));

	gl2d::Text lastInput(font, "Move a stick or press a button", 22.0f);
	lastInput.setPosition(gl2d::Vec2(30.0f, 540.0f));
	lastInput.setColor(gl2d::Color(235, 200, 60));

	gl2d::Text hint(font, "Escape to quit", 16.0f);
	hint.setPosition(gl2d::Vec2(30.0f, 580.0f));
	hint.setColor(gl2d::Color(120, 120, 130));

	std::array<gl2d::RectangleShape, BUTTONS.size()> cells = [] {
		auto build = [](std::size_t index) {
			gl2d::RectangleShape cell(CELL_SIZE);
			cell.setPosition(cellPosition(index));
			cell.setColor(CELL_COLOR_IDLE);
			return cell;
		};
		return std::array<gl2d::RectangleShape, BUTTONS.size()> {
			build(0), build(1), build(2), build(3), build(4),
			build(5), build(6), build(7), build(8), build(9),
			build(10), build(11), build(12), build(13), build(14),
		};
	}();

	std::array<gl2d::Text, BUTTONS.size()> cellLabels = [&font] {
		auto build = [&font](std::size_t index) {
			gl2d::Text label(font, BUTTONS[index].label, 18.0f);
			label.setOrigin(label.getLocalBounds().getSize() * 0.5f);
			label.setPosition(cellPosition(index) + CELL_SIZE * 0.5f);
			return label;
		};
		return std::array<gl2d::Text, BUTTONS.size()> {
			build(0), build(1), build(2), build(3), build(4),
			build(5), build(6), build(7), build(8), build(9),
			build(10), build(11), build(12), build(13), build(14),
		};
	}();

	gl2d::CircleShape leftStickRing(STICK_RADIUS);
	leftStickRing.setOrigin(gl2d::Vec2(STICK_RADIUS, STICK_RADIUS));
	leftStickRing.setPosition(LEFT_STICK_CENTER);
	leftStickRing.setColor(gl2d::Color(28, 28, 36));
	leftStickRing.setOutlineColor(gl2d::Color(90, 90, 100));
	leftStickRing.setOutlineThickness(3.0f);

	gl2d::CircleShape rightStickRing(STICK_RADIUS);
	rightStickRing.setOrigin(gl2d::Vec2(STICK_RADIUS, STICK_RADIUS));
	rightStickRing.setPosition(RIGHT_STICK_CENTER);
	rightStickRing.setColor(gl2d::Color(28, 28, 36));
	rightStickRing.setOutlineColor(gl2d::Color(90, 90, 100));
	rightStickRing.setOutlineThickness(3.0f);

	gl2d::CircleShape leftStickDot(STICK_DOT_RADIUS);
	leftStickDot.setOrigin(gl2d::Vec2(STICK_DOT_RADIUS, STICK_DOT_RADIUS));
	leftStickDot.setColor(gl2d::Color(230, 200, 60));

	gl2d::CircleShape rightStickDot(STICK_DOT_RADIUS);
	rightStickDot.setOrigin(gl2d::Vec2(STICK_DOT_RADIUS, STICK_DOT_RADIUS));
	rightStickDot.setColor(gl2d::Color(230, 200, 60));

	gl2d::RectangleShape leftTriggerTrack(gl2d::Vec2(TRIGGER_WIDTH, TRIGGER_HEIGHT));
	leftTriggerTrack.setPosition(gl2d::Vec2(LEFT_TRIGGER_X, TRIGGER_TOP));
	leftTriggerTrack.setColor(gl2d::Color(28, 28, 36));

	gl2d::RectangleShape rightTriggerTrack(gl2d::Vec2(TRIGGER_WIDTH, TRIGGER_HEIGHT));
	rightTriggerTrack.setPosition(gl2d::Vec2(RIGHT_TRIGGER_X, TRIGGER_TOP));
	rightTriggerTrack.setColor(gl2d::Color(28, 28, 36));

	gl2d::RectangleShape leftTriggerFill;
	leftTriggerFill.setColor(gl2d::Color(80, 200, 230));

	gl2d::RectangleShape rightTriggerFill;
	rightTriggerFill.setColor(gl2d::Color(230, 120, 60));

	gl2d::Text leftTriggerLabel(font, "LT", 16.0f);
	leftTriggerLabel.setOrigin(leftTriggerLabel.getLocalBounds().getSize() * 0.5f);
	leftTriggerLabel.setPosition(gl2d::Vec2(LEFT_TRIGGER_X + TRIGGER_WIDTH * 0.5f, TRIGGER_TOP + TRIGGER_HEIGHT + 16.0f));
	leftTriggerLabel.setColor(gl2d::Color(190, 190, 200));

	gl2d::Text rightTriggerLabel(font, "RT", 16.0f);
	rightTriggerLabel.setOrigin(rightTriggerLabel.getLocalBounds().getSize() * 0.5f);
	rightTriggerLabel.setPosition(gl2d::Vec2(RIGHT_TRIGGER_X + TRIGGER_WIDTH * 0.5f, TRIGGER_TOP + TRIGGER_HEIGHT + 16.0f));
	rightTriggerLabel.setColor(gl2d::Color(190, 190, 200));

	std::array<bool, BUTTONS.size()> wasButtonPressed{};
	std::array<bool, AXES.size()> wasAxisActive{};

	while (!window.shouldClose()) {
		while (std::optional<gl2d::Event> event = window.pollEvent()) {
			if (event->is<gl2d::Event::Closed>()) {
				window.close();
			} else if (const auto* key = event->getIf<gl2d::Event::KeyPressed>()) {
				if (key->code == gl2d::Keyboard::Key::Escape) {
					window.close();
				}
			} else if (const auto* connected = event->getIf<gl2d::Event::GamepadConnected>()) {
				char buffer[64];
				std::snprintf(buffer, sizeof(buffer), "Gamepad %u connected", connected->id);
				lastInput.setString(buffer);
			} else if (const auto* disconnected = event->getIf<gl2d::Event::GamepadDisconnected>()) {
				char buffer[64];
				std::snprintf(buffer, sizeof(buffer), "Gamepad %u disconnected", disconnected->id);
				lastInput.setString(buffer);
			}
		}

		std::optional<unsigned int> activeId = findConnectedGamepad();
		if (activeId) {
			char buffer[128];
			std::snprintf(buffer, sizeof(buffer), "Gamepad %u: %s", *activeId,
					gl2d::Gamepad::getName(*activeId).c_str());
			status.setString(buffer);
		} else {
			status.setString("No gamepad connected -- plug one in");
		}

		for (std::size_t i = 0; i < BUTTONS.size(); ++i) {
			bool pressed = activeId && gl2d::Gamepad::isButtonPressed(*activeId, BUTTONS[i].button);
			cells[i].setColor(pressed ? CELL_COLOR_PRESSED : CELL_COLOR_IDLE);
			if (pressed && !wasButtonPressed[i]) {
				char buffer[64];
				std::snprintf(buffer, sizeof(buffer), "Button pressed: %s", BUTTONS[i].label);
				lastInput.setString(buffer);
			}
			wasButtonPressed[i] = pressed;
		}

		std::array<float, AXES.size()> axisValues{};
		for (std::size_t i = 0; i < AXES.size(); ++i) {
			/* A disconnected trigger's rest value is -1 (see Gamepad::getAxisPosition), not 0 -- using
			 * 0 here would read as "already pulled past TRIGGER_ACTIVE_THRESHOLD" and both fire a
			 * spurious "Axis moved" event and draw the trigger bar half-full before any gamepad is
			 * ever connected. */
			float value = activeId ? gl2d::Gamepad::getAxisPosition(*activeId, AXES[i].axis)
					: (AXES[i].isTrigger ? -1.0f : 0.0f);
			axisValues[i] = value;

			bool active = AXES[i].isTrigger ? (value > TRIGGER_ACTIVE_THRESHOLD)
					: (std::fabs(value) > STICK_DEADZONE);
			if (active && !wasAxisActive[i]) {
				char buffer[64];
				std::snprintf(buffer, sizeof(buffer), "Axis moved: %s (%.2f)", AXES[i].label,
						static_cast<double>(value));
				lastInput.setString(buffer);
			}
			wasAxisActive[i] = active;
		}

		gl2d::Vec2 leftStickOffset = clampToUnitLength(gl2d::Vec2(axisValues[0], axisValues[1]));
		leftStickDot.setPosition(LEFT_STICK_CENTER + leftStickOffset * (STICK_RADIUS - STICK_DOT_RADIUS));

		gl2d::Vec2 rightStickOffset = clampToUnitLength(gl2d::Vec2(axisValues[2], axisValues[3]));
		rightStickDot.setPosition(RIGHT_STICK_CENTER + rightStickOffset * (STICK_RADIUS - STICK_DOT_RADIUS));

		/* Trigger axes rest at -1 (released) and reach 1 (fully pulled) -- see Gamepad::getAxisPosition
		 * -- remapped here to [0, 1] purely for the bar's fill ratio. */
		float leftTriggerRatio = (axisValues[4] + 1.0f) * 0.5f;
		leftTriggerFill.setSize(gl2d::Vec2(TRIGGER_WIDTH, TRIGGER_HEIGHT * leftTriggerRatio));
		leftTriggerFill.setPosition(gl2d::Vec2(LEFT_TRIGGER_X, TRIGGER_TOP + TRIGGER_HEIGHT * (1.0f - leftTriggerRatio)));

		float rightTriggerRatio = (axisValues[5] + 1.0f) * 0.5f;
		rightTriggerFill.setSize(gl2d::Vec2(TRIGGER_WIDTH, TRIGGER_HEIGHT * rightTriggerRatio));
		rightTriggerFill.setPosition(gl2d::Vec2(RIGHT_TRIGGER_X, TRIGGER_TOP + TRIGGER_HEIGHT * (1.0f - rightTriggerRatio)));

		window.clear(gl2d::Color(18, 18, 24));

		window.draw(header);
		window.draw(status);

		for (std::size_t i = 0; i < cells.size(); ++i) {
			window.draw(cells[i]);
			window.draw(cellLabels[i]);
		}

		window.draw(leftStickRing);
		window.draw(rightStickRing);
		window.draw(leftStickDot);
		window.draw(rightStickDot);

		window.draw(leftTriggerTrack);
		window.draw(rightTriggerTrack);
		window.draw(leftTriggerFill);
		window.draw(rightTriggerFill);
		window.draw(leftTriggerLabel);
		window.draw(rightTriggerLabel);

		window.draw(lastInput);
		window.draw(hint);

		window.display();
	}

	return 0;
}
