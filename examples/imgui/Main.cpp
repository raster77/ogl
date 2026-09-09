#include "gl2d/Gl2d.hpp"

#include "imgui.h"

int main() {
	gl2d::WindowProps windowProps("gl2d imgui", 1280, 720);
	gl2d::RenderWindow window(windowProps);

	/* Constructed after the window (GLFW callback chaining) and declared after it, so destroyed
	 * before it: the ImGui backends must shut down while the GL context is still alive. */
	gl2d::ImGuiLayer ui(window);

	gl2d::CircleShape circle(64.0f);
	circle.setOrigin(gl2d::Vec2(64.0f, 64.0f));
	circle.setPosition(gl2d::Vec2(640.0f, 360.0f));

	float radius = 64.0f;
	float color[3] = { 0.25f, 0.65f, 0.95f };
	bool showDemo = false;
	gl2d::Vec2 lastWorldClick(0.0f, 0.0f);

	while (!window.shouldClose()) {
		while (std::optional<gl2d::Event> event = window.pollEvent()) {
			if (event->is<gl2d::Event::Closed>()) {
				window.close();
			}

			/* The click must not fall through an ImGui panel: WantCaptureMouse is the standard
			 * check, valid as soon as the previous frame's newFrame() has run. */
			if (const auto* pressed = event->getIf<gl2d::Event::MouseButtonPressed>()) {
				if (!ui.wantsMouse()) {
					lastWorldClick = window.mapPixelToCoords(pressed->position);
				}
			}
		}

		/* After the event loop: it is pollEvent that pumps GLFW, and so what feeds ImGui. */
		ui.newFrame();

		ImGui::Begin("gl2d");
		ImGui::SliderFloat("radius", &radius, 8.0f, 200.0f);
		ImGui::ColorEdit3("color", color);
		ImGui::Checkbox("ImGui demo window", &showDemo);
		ImGui::Text("last world click: %.0f, %.0f", lastWorldClick.x, lastWorldClick.y);
		ImGui::Text("%.1f FPS", static_cast<double>(ImGui::GetIO().Framerate));
		ImGui::End();

		if (showDemo) {
			ImGui::ShowDemoWindow(&showDemo);
		}

		circle.setRadius(radius);
		circle.setOrigin(gl2d::Vec2(radius, radius));
		circle.setColor(gl2d::Color(static_cast<uint8_t>(color[0] * 255.0f),
				static_cast<uint8_t>(color[1] * 255.0f), static_cast<uint8_t>(color[2] * 255.0f)));

		window.clear(gl2d::Color(18, 18, 24));
		window.draw(circle);
		ui.render();
		window.display();
	}

	return 0;
}
