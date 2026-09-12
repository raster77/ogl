#include "gl2d/Gl2d.hpp"
#include <cstdio>

static int fails = 0;
static void check(const char* what, bool ok) {
	std::printf("  %-60s %s\n", what, ok ? "OK" : "FAIL");
	if (!ok) ++fails;
}

int main() {
	/* Before any RenderWindow exists, GLFW is not initialized and not even its error callback is
	 * installed, so an unguarded query would fail invisibly rather than returning these. */
	std::printf("Before GLFW is initialized (no RenderWindow yet):\n");
	check("isConnected(0) is false", !gl2d::Gamepad::isConnected(0));
	check("isButtonPressed(0, A) is false",
			!gl2d::Gamepad::isButtonPressed(0, gl2d::Gamepad::Button::A));
	check("getAxisPosition(0, LeftX) is 0",
			gl2d::Gamepad::getAxisPosition(0, gl2d::Gamepad::Axis::LeftX) == 0.0f);
	check("getName(0) is empty", gl2d::Gamepad::getName(0).empty());

	gl2d::WindowProps props("GamepadApi", 200, 200);
	gl2d::RenderWindow window(props);

	/* Gamepad's own queries need no window/GL context at all -- GLFW tracks joystick/gamepad state
	 * process-wide -- but glfwInit() itself needs a display connection, same requirement every
	 * other test in this suite shares; see RenderWindowApi.cpp for why 77 is returned here. */
	if (!window.getNativeWindow()) {
		std::printf("SKIP: no OpenGL context available\n");
		return 77;
	}

	std::printf("Out-of-range id:\n");
	check("isConnected(COUNT) is false", !gl2d::Gamepad::isConnected(gl2d::Gamepad::COUNT));
	check("isButtonPressed(COUNT, A) is false",
			!gl2d::Gamepad::isButtonPressed(gl2d::Gamepad::COUNT, gl2d::Gamepad::Button::A));
	check("getAxisPosition(COUNT, LeftX) is 0",
			gl2d::Gamepad::getAxisPosition(gl2d::Gamepad::COUNT, gl2d::Gamepad::Axis::LeftX) == 0.0f);
	check("getName(COUNT) is empty", gl2d::Gamepad::getName(gl2d::Gamepad::COUNT).empty());

	std::printf("Out-of-enum value (cast in from outside, e.g. a config file):\n");
	check("isButtonPressed(0, Button(99)) is false",
			!gl2d::Gamepad::isButtonPressed(0, static_cast<gl2d::Gamepad::Button>(99)));
	check("getAxisPosition(0, Axis(99)) is 0",
			gl2d::Gamepad::getAxisPosition(0, static_cast<gl2d::Gamepad::Axis>(99)) == 0.0f);

	std::printf("Every Button/Axis enumerator maps without crashing (id 0, disconnected or not):\n");
	bool connected = gl2d::Gamepad::isConnected(0);
	std::printf("  (gamepad 0 %s connected -- either way, no query below may crash)\n",
			connected ? "is" : "is not");

	const gl2d::Gamepad::Button buttons[] = {
		gl2d::Gamepad::Button::A, gl2d::Gamepad::Button::B, gl2d::Gamepad::Button::X,
		gl2d::Gamepad::Button::Y, gl2d::Gamepad::Button::LeftBumper,
		gl2d::Gamepad::Button::RightBumper, gl2d::Gamepad::Button::Back,
		gl2d::Gamepad::Button::Start, gl2d::Gamepad::Button::Guide,
		gl2d::Gamepad::Button::LeftThumb, gl2d::Gamepad::Button::RightThumb,
		gl2d::Gamepad::Button::DPadUp, gl2d::Gamepad::Button::DPadRight,
		gl2d::Gamepad::Button::DPadDown, gl2d::Gamepad::Button::DPadLeft,
	};
	bool anyButtonPressed = false;
	for (gl2d::Gamepad::Button b : buttons) {
		anyButtonPressed = anyButtonPressed || gl2d::Gamepad::isButtonPressed(0, b);
	}
	check("all 15 buttons queried", true);
	if (!connected) {
		check("no button reads pressed on a disconnected gamepad", !anyButtonPressed);
	}

	const gl2d::Gamepad::Axis axes[] = {
		gl2d::Gamepad::Axis::LeftX, gl2d::Gamepad::Axis::LeftY, gl2d::Gamepad::Axis::RightX,
		gl2d::Gamepad::Axis::RightY, gl2d::Gamepad::Axis::LeftTrigger,
		gl2d::Gamepad::Axis::RightTrigger,
	};
	bool anyAxisNonZero = false;
	for (gl2d::Gamepad::Axis a : axes) {
		anyAxisNonZero = anyAxisNonZero || gl2d::Gamepad::getAxisPosition(0, a) != 0.0f;
	}
	check("all 6 axes queried", true);
	if (!connected) {
		check("every axis reads 0 on a disconnected gamepad", !anyAxisNonZero);
	}

	std::printf("Event round trip:\n");
	gl2d::Event connectedEvent(gl2d::Event::GamepadConnected{3});
	check("is<GamepadConnected>()", connectedEvent.is<gl2d::Event::GamepadConnected>());
	check("not is<GamepadDisconnected>()", !connectedEvent.is<gl2d::Event::GamepadDisconnected>());
	const auto* connectedPayload = connectedEvent.getIf<gl2d::Event::GamepadConnected>();
	check("getIf<GamepadConnected>() non-null", connectedPayload != nullptr);
	check("id round-trips", connectedPayload && connectedPayload->id == 3);

	gl2d::Event disconnectedEvent(gl2d::Event::GamepadDisconnected{5});
	const auto* disconnectedPayload = disconnectedEvent.getIf<gl2d::Event::GamepadDisconnected>();
	check("getIf<GamepadDisconnected>() non-null", disconnectedPayload != nullptr);
	check("id round-trips", disconnectedPayload && disconnectedPayload->id == 5);

	std::printf("\n%s\n", fails == 0 ? "ALL PASS" : "TESTS FAILED");
	return fails == 0 ? 0 : 1;
}
