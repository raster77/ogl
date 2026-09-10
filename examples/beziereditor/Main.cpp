#include "gl2d/Gl2d.hpp"

#include "imgui.h"

#include <array>
#include <cstdint>
#include <cstddef>
#include <optional>

/*
 * An interactive cubic Bezier curve tool: drag the four control points with the mouse, tune the
 * stroke with the ImGui panel, and watch a marker travel along the curve at a constant speed.
 *
 * gl2d has no dedicated curve shape -- the curve itself is a gl2d::Path2D (moveTo + bezierCurveTo)
 * stroked through gl2d::Canvas, the same "build a Path2D once, draw/query it repeatedly" idiom
 * examples/canvasui uses for its buttons and slider, except this one's Path2D is rebuilt every
 * frame from the dragged control points rather than kept fixed. The marker demonstrates
 * Path2D::getPointAt/getTangentAt: both are parameterized by arc length, not by point index, so a
 * gl2d::Tween<float> driving t linearly from 0 to 1 moves the marker at a constant speed along the
 * curve even though bezierCurveTo's own flattened points are spaced unevenly (denser where the
 * curve bends more).
 *
 * Controls:
 *   drag a handle    move that control point (white: curve endpoints, blue: the two that steer it)
 *   the panel        line width/color, control polygon toggle, marker animation, reset
 *   Escape           quit
 */

namespace {

constexpr float WINDOW_WIDTH = 1280.0f;
constexpr float WINDOW_HEIGHT = 720.0f;

constexpr float ENDPOINT_VISUAL_RADIUS = 9.0f;
constexpr float CONTROL_VISUAL_RADIUS = 7.0f;
constexpr float HANDLE_HIT_RADIUS = 14.0f;
constexpr float MARKER_RADIUS = 8.0f;
constexpr float TANGENT_LENGTH = 50.0f;

const gl2d::Color BACKGROUND_COLOR(20, 20, 26);
const gl2d::Color CONTROL_POLYGON_COLOR(110, 110, 125);
const gl2d::Color ENDPOINT_COLOR(230, 230, 240);
const gl2d::Color HANDLE_COLOR(90, 170, 230);
const gl2d::Color HANDLE_HOVER_COLOR(255, 210, 90);
const gl2d::Color MARKER_COLOR(255, 140, 60);
const gl2d::Color TANGENT_COLOR(255, 140, 60);

gl2d::Color toColor(const float rgb[3]) {
	return gl2d::Color(static_cast<uint8_t>(rgb[0] * 255.0f), static_cast<uint8_t>(rgb[1] * 255.0f),
			static_cast<uint8_t>(rgb[2] * 255.0f));
}

} /* namespace */

int main() {
	gl2d::WindowProps windowProps("gl2d bezier editor", static_cast<int>(WINDOW_WIDTH),
			static_cast<int>(WINDOW_HEIGHT));
	gl2d::RenderWindow window(windowProps);

	/* Constructed after the window (GLFW callback chaining) and declared after it, so destroyed
	 * before it: the ImGui backends must shut down while the GL context is still alive. */
	gl2d::ImGuiLayer ui(window);
	gl2d::Canvas canvas(window);

	const std::array<gl2d::Vec2, 4> DEFAULT_CONTROL_POINTS = { {
		gl2d::Vec2(180.0f, 520.0f),
		gl2d::Vec2(420.0f, 120.0f),
		gl2d::Vec2(860.0f, 620.0f),
		gl2d::Vec2(1100.0f, 200.0f),
	} };
	std::array<gl2d::Vec2, 4> controlPoints = DEFAULT_CONTROL_POINTS;

	float lineWidth = 4.0f;
	float curveColor[3] = { 90.0f / 255.0f, 200.0f / 255.0f, 255.0f / 255.0f };
	bool showControlPolygon = true;
	bool animateMarker = true;
	bool showTangent = true;
	float markerDuration = 2.5f;

	gl2d::Tween<float> markerTween(0.0f, 1.0f, gl2d::Time::seconds(markerDuration));
	markerTween.setLooping(true);

	gl2d::Clock frameClock;
	int draggingIndex = -1;

	while (!window.shouldClose()) {
		gl2d::Vec2 mouse = gl2d::Mouse::getPosition(window);

		while (std::optional<gl2d::Event> event = window.pollEvent()) {
			if (event->is<gl2d::Event::Closed>()) {
				window.close();
			} else if (const auto* key = event->getIf<gl2d::Event::KeyPressed>()) {
				if (!ui.wantsKeyboard() && key->code == gl2d::Keyboard::Key::Escape) {
					window.close();
				}
			} else if (const auto* pressed = event->getIf<gl2d::Event::MouseButtonPressed>()) {
				/* The click must not fall through the panel -- see examples/imgui. */
				if (!ui.wantsMouse() && pressed->button == gl2d::Mouse::Button::Left) {
					for (std::size_t i = 0; i < controlPoints.size(); ++i) {
						if (gl2d::distance(controlPoints[i], mouse) <= HANDLE_HIT_RADIUS) {
							draggingIndex = static_cast<int>(i);
							break;
						}
					}
				}
			} else if (const auto* released = event->getIf<gl2d::Event::MouseButtonReleased>()) {
				if (released->button == gl2d::Mouse::Button::Left) {
					draggingIndex = -1;
				}
			}
		}

		if (draggingIndex >= 0) {
			controlPoints[static_cast<std::size_t>(draggingIndex)] = mouse;
		}

		/* After the event loop: it is pollEvent that pumps GLFW, and so what feeds ImGui. */
		ui.newFrame();

		ImGui::Begin("gl2d bezier editor");
		ImGui::TextWrapped("Drag the four handles below. White handles are the curve's endpoints, "
				"blue ones steer it.");
		ImGui::SliderFloat("line width", &lineWidth, 1.0f, 16.0f);
		ImGui::ColorEdit3("curve color", curveColor);
		ImGui::Checkbox("show control polygon", &showControlPolygon);

		ImGui::SeparatorText("marker (Path2D::getPointAt/getTangentAt)");
		ImGui::Checkbox("animate marker", &animateMarker);
		ImGui::Checkbox("show tangent", &showTangent);
		if (ImGui::SliderFloat("duration (s)", &markerDuration, 0.5f, 8.0f)) {
			markerTween = gl2d::Tween<float>(0.0f, 1.0f, gl2d::Time::seconds(markerDuration));
			markerTween.setLooping(true);
		}

		if (ImGui::Button("reset control points")) {
			controlPoints = DEFAULT_CONTROL_POINTS;
		}

		ImGui::Text("%.1f FPS", static_cast<double>(ImGui::GetIO().Framerate));
		ImGui::End();

		gl2d::Time deltaTime = frameClock.restart();
		if (animateMarker) {
			markerTween.update(deltaTime);
		}

		/* Rebuilt every frame from the (possibly just-dragged) control points -- see the top-of-file
		 * documentation for why this doesn't need to be the reused-across-frames Path2D the class's
		 * own documentation describes as the common case. */
		gl2d::Path2D curvePath;
		curvePath.moveTo(controlPoints[0].x, controlPoints[0].y);
		curvePath.bezierCurveTo(controlPoints[1].x, controlPoints[1].y, controlPoints[2].x,
				controlPoints[2].y, controlPoints[3].x, controlPoints[3].y);

		window.clear(BACKGROUND_COLOR);
		canvas.resetTransform();

		if (showControlPolygon) {
			canvas.setLineDash({ 6.0f, 6.0f });
			canvas.setStrokeColor(CONTROL_POLYGON_COLOR);
			canvas.setLineWidth(1.5f);
			canvas.beginPath();
			canvas.moveTo(controlPoints[0].x, controlPoints[0].y);
			canvas.lineTo(controlPoints[1].x, controlPoints[1].y);
			canvas.lineTo(controlPoints[2].x, controlPoints[2].y);
			canvas.lineTo(controlPoints[3].x, controlPoints[3].y);
			canvas.stroke();
			canvas.setLineDash({});
		}

		canvas.setStrokeColor(toColor(curveColor));
		canvas.setLineWidth(lineWidth);
		canvas.stroke(curvePath);

		for (std::size_t i = 0; i < controlPoints.size(); ++i) {
			bool isEndpoint = (i == 0 || i == 3);
			bool hovered = gl2d::distance(controlPoints[i], mouse) <= HANDLE_HIT_RADIUS;
			gl2d::Color handleColor = hovered ? HANDLE_HOVER_COLOR : (isEndpoint ? ENDPOINT_COLOR : HANDLE_COLOR);

			canvas.save();
			canvas.translate(controlPoints[i].x, controlPoints[i].y);
			canvas.setFillColor(handleColor);
			canvas.beginPath();
			canvas.arc(0.0f, 0.0f, isEndpoint ? ENDPOINT_VISUAL_RADIUS : CONTROL_VISUAL_RADIUS, 0.0f,
					2.0f * gl2d::PI);
			canvas.fill();
			canvas.restore();
		}

		if (animateMarker) {
			gl2d::Vec2 markerPos = curvePath.getPointAt(0, markerTween.getValue());

			if (showTangent) {
				gl2d::Vec2 tangent = curvePath.getTangentAt(0, markerTween.getValue());
				gl2d::Vec2 tip = markerPos + tangent * TANGENT_LENGTH;

				canvas.resetTransform();
				canvas.setStrokeColor(TANGENT_COLOR);
				canvas.setLineWidth(2.0f);
				canvas.beginPath();
				canvas.moveTo(markerPos.x, markerPos.y);
				canvas.lineTo(tip.x, tip.y);
				canvas.stroke();
			}

			canvas.resetTransform();
			canvas.translate(markerPos.x, markerPos.y);
			canvas.setFillColor(MARKER_COLOR);
			canvas.beginPath();
			canvas.arc(0.0f, 0.0f, MARKER_RADIUS, 0.0f, 2.0f * gl2d::PI);
			canvas.fill();
		}

		ui.render();
		window.display();
	}

	return 0;
}
