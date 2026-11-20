#ifndef EVENT_HPP_
#define EVENT_HPP_

#include "gl2d/Keyboard.hpp"
#include "gl2d/Math.hpp"
#include "gl2d/Mouse.hpp"

#include <type_traits>
#include <variant>

namespace gl2d {

/**
 * @brief A window or input event.
 *
 * Wraps one of the nested payload types below in a `std::variant`. Retrieve one from
 * `RenderWindow::pollEvent`, then narrow it with `is<T>()`/`getIf<T>()`:
 * @code
 * while (std::optional<gl2d::Event> event = window.pollEvent()) {
 *     if (event->is<gl2d::Event::Closed>()) {
 *         window.close();
 *     } else if (const auto* moved = event->getIf<gl2d::Event::MouseMoved>()) {
 *         ...
 *     }
 * }
 * @endcode
 */
class Event {
public:
	/** @brief The window was asked to close (e.g. the OS close button). Does not close it -- call
	 * `RenderWindow::close()` in response. */
	struct Closed {
	};

	/** @brief The window's framebuffer was resized. */
	struct Resized {
		/** @brief New framebuffer width, in pixels. */
		int width;

		/** @brief New framebuffer height, in pixels. */
		int height;
	};

	/** @brief The window gained input focus. */
	struct FocusGained {
	};

	/** @brief The window lost input focus. */
	struct FocusLost {
	};

	/** @brief A Unicode character was entered, e.g. for text input fields. */
	struct TextEntered {
		/** @brief The entered character's Unicode code point. */
		char32_t unicode;
	};

	/** @brief A key was pressed, or is auto-repeating while held down. */
	struct KeyPressed {
		/**
		 * @brief Key that was pressed, as the character it types in the active layout: the key
		 * labelled "Z" is `Key::Z` on QWERTY and AZERTY alike. The one to test for a shortcut.
		 */
		Keyboard::Key code;

		/**
		 * @brief Physical position of the key that was pressed, named after the US layout: the key
		 * labelled "Z" on AZERTY is `Scancode::W`. The one to test for a movement binding.
		 */
		Keyboard::Scancode scancode;

		/** @brief Whether an Alt key was held. */
		bool alt;

		/** @brief Whether a Control key was held. */
		bool control;

		/** @brief Whether a Shift key was held. */
		bool shift;

		/** @brief Whether a system key (Windows/Cmd) was held. */
		bool system;

		/**
		 * @brief Whether this event is an auto-repeat of a key already held down (`false` for the
		 * initial press). Test it to keep a toggle (pause, fullscreen) from firing in a loop.
		 */
		bool repeat = false;
	};

	/** @brief A key was released. */
	struct KeyReleased {
		/**
		 * @brief Key that was released, as the character it types in the active layout: the key
		 * labelled "Z" is `Key::Z` on QWERTY and AZERTY alike. The one to test for a shortcut.
		 */
		Keyboard::Key code;

		/**
		 * @brief Physical position of the key that was released, named after the US layout: the key
		 * labelled "Z" on AZERTY is `Scancode::W`. The one to test for a movement binding.
		 */
		Keyboard::Scancode scancode;

		/** @brief Whether an Alt key was held. */
		bool alt;

		/** @brief Whether a Control key was held. */
		bool control;

		/** @brief Whether a Shift key was held. */
		bool shift;

		/** @brief Whether a system key (Windows/Cmd) was held. */
		bool system;
	};

	/** @brief The mouse cursor moved within the window. */
	struct MouseMoved {
		/** @brief New cursor position; see `Mouse::getPosition` for the coordinate space. */
		Vec2 position;
	};

	/** @brief The mouse cursor entered the window. */
	struct MouseEntered {
	};

	/** @brief The mouse cursor left the window. */
	struct MouseLeft {
	};

	/** @brief A mouse button was pressed. */
	struct MouseButtonPressed {
		/** @brief Button that was pressed. */
		Mouse::Button button;

		/** @brief Cursor position at the time of the press; see `Mouse::getPosition`. */
		Vec2 position;
	};

	/** @brief A mouse button was released. */
	struct MouseButtonReleased {
		/** @brief Button that was released. */
		Mouse::Button button;

		/** @brief Cursor position at the time of the release; see `Mouse::getPosition`. */
		Vec2 position;
	};

	/** @brief The mouse wheel was scrolled. */
	struct MouseWheelScrolled {
		/** @brief Horizontal scroll amount; positive is right, matching GLFW's scroll callback. */
		float deltaX;

		/** @brief Vertical scroll amount; positive is up, matching GLFW's scroll callback. */
		float deltaY;

		/** @brief Cursor position at the time of the scroll; see `Mouse::getPosition`. */
		Vec2 position;
	};

	/** @brief A gamepad was connected. Broadcast to every open `RenderWindow`'s queue, since GLFW
	 * tracks joysticks/gamepads process-wide rather than per window -- see `Gamepad`. */
	struct GamepadConnected {
		/** @brief Slot the gamepad connected at; see `Gamepad`'s `id` parameter. */
		unsigned int id;
	};

	/** @brief A gamepad was disconnected. Broadcast the same way as `GamepadConnected`. */
	struct GamepadDisconnected {
		/** @brief Slot the gamepad disconnected from; see `Gamepad`'s `id` parameter. */
		unsigned int id;
	};

private:
	/* Named ahead of the constructor below so its `requires`-clause can reference it: without the
	 * constraint, an unrelated type (`Event e(42);`) compiled anyway and failed deep inside
	 * std::variant's own overload resolution instead of at this call site. */
	using Payload = std::variant<Closed, Resized, FocusGained, FocusLost, TextEntered, KeyPressed,
			KeyReleased, MouseMoved, MouseEntered, MouseLeft, MouseButtonPressed,
			MouseButtonReleased, MouseWheelScrolled, GamepadConnected, GamepadDisconnected>;

public:
	/**
	 * @brief Builds an event wrapping a concrete payload.
	 *
	 * Not `explicit`, so a payload can be handed straight to code expecting an `Event` (e.g.
	 * `RenderWindow`'s internal event queue). Constrained to the nested payload types above, so
	 * passing an unrelated type is a clear error at the call site rather than a failure inside
	 * `std::variant`'s own constructor overload resolution.
	 *
	 * @tparam T One of the nested payload types above.
	 * @param event Payload to wrap.
	 */
	template <typename T>
	requires std::is_constructible_v<Payload, const T&>
	Event(const T& event) : data(event) {
	}

	/**
	 * @brief Tells whether this event holds the given payload type.
	 *
	 * @tparam T One of the nested payload types above.
	 * @return `true` if this event is a `T`.
	 */
	template <typename T>
	bool is() const {
		return std::holds_alternative<T>(data);
	}

	/**
	 * @brief Gets this event's payload as the given type.
	 *
	 * @tparam T One of the nested payload types above.
	 * @return A pointer to the payload if this event is a `T`, `nullptr` otherwise.
	 */
	template <typename T>
	const T* getIf() const {
		return std::get_if<T>(&data);
	}

private:
	Payload data;
};

} /* namespace gl2d */

#endif /* EVENT_HPP_ */
