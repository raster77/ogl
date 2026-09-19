#include "gl2d/Gl2d.hpp"

#include "imgui.h"
#include "imgui_stdlib.h"

#include <cstdint>
#include <memory>
#include <optional>
#include <string>

/*
 * Demonstrates gl2d::ImGuiLayer driving a scene: the same glow-halo setup as examples/glow, but
 * every knob examples/glow drives from the keyboard -- and, on top of that, the scene content
 * itself (the sign text, the orb and chip colors/sizes) -- is instead an ImGui panel edited live.
 * gl2d and ImGui share nothing about the scene: ImGui only ever writes into plain floats/gl2d
 * types that the render loop reads afterwards, the same "UI observes/mutates state, render loop
 * draws state" split any application built on ImGuiLayer would use.
 *
 * Controls:
 *   the "gl2d imgui glow" panel   every parameter below
 *   F11                           toggle fullscreen
 *   Escape                        quit
 *
 * Both keys are ignored while ImGui holds the keyboard (see the wantsKeyboard() guard below).
 */

int main() {
	gl2d::WindowProps windowProps("gl2d imgui glow", 1280, 720);
	gl2d::RenderWindow window(windowProps);

	/* Constructed after the window (GLFW callback chaining) and declared after it, so destroyed
	 * before it: the ImGui backends must shut down while the GL context is still alive. */
	gl2d::ImGuiLayer ui(window);

	uint32_t width = static_cast<uint32_t>(window.getWidth());
	uint32_t height = static_cast<uint32_t>(window.getHeight());

	/* Window-sized, so the full-screen quad below fills the window exactly. Kept in unique_ptrs --
	 * RenderTexture has neither copy nor move -- so a resize (a fullscreen switch included) can
	 * replace them with ones matching the new size instead of leaving the old resolution stretched
	 * or letterboxed. */
	auto contentLayer = std::make_unique<gl2d::RenderTexture>(width, height);
	auto glowingLayer = std::make_unique<gl2d::RenderTexture>(width, height);

	gl2d::GlowEffect glow(6.0f, gl2d::Color(80, 220, 255), 1.8f);

	auto font = std::make_shared<gl2d::Font>("assets/Roboto-Regular.ttf");

	gl2d::Vec2 windowSize(static_cast<float>(width), static_cast<float>(height));
	gl2d::Vec2 center = windowSize * 0.5f;

	std::string signString = "GL2D";
	gl2d::Text signText(font, signString, 140.0f);
	signText.setColor(gl2d::Color::WHITE);

	gl2d::Text captionText(font, "driven live from the panel on the right", 22.0f);
	captionText.setColor(gl2d::Color::WHITE);
	gl2d::Vec2 captionBounds = captionText.getLocalBounds().getSize();
	captionText.setOrigin(captionBounds * 0.5f);
	captionText.setPosition(center + gl2d::Vec2(0.0f, 10.0f));

	float orbRadius = 55.0f;
	gl2d::CircleShape orb(orbRadius);
	orb.setPosition(center + gl2d::Vec2(-380.0f, 120.0f));
	orb.setColor(gl2d::Color::WHITE);
	float orbColor[3] = { 1.0f, 1.0f, 1.0f };

	gl2d::Vec2 chipSize(140.0f, 70.0f);
	gl2d::RectangleShape chip;
	chip.setPosition(center + gl2d::Vec2(380.0f, 120.0f));
	chip.setColor(gl2d::Color::WHITE);
	float chipColor[3] = { 1.0f, 1.0f, 1.0f };

	float glowColor[3] = { 80.0f / 255.0f, 220.0f / 255.0f, 255.0f / 255.0f };
	bool compareBypass = false;

	float pageColor[3] = { 12.0f / 255.0f, 12.0f / 255.0f, 16.0f / 255.0f };

	while (!window.shouldClose()) {
		while (std::optional<gl2d::Event> event = window.pollEvent()) {
			if (event->is<gl2d::Event::Closed>()) {
				window.close();
			} else if (const auto* key = event->getIf<gl2d::Event::KeyPressed>()) {
				/* The shortcuts must not fire through the panel's "sign text" field: ImGui's GLFW
				 * callbacks chain onto the ones RenderWindow installed, which keep filling the Event
				 * queue whether or not ImGui is capturing -- so Escape pressed to cancel an edit
				 * would quit the application. WantCaptureKeyboard is the standard check, the
				 * keyboard counterpart of the wantsMouse() guard in examples/imgui. */
				if (!ui.wantsKeyboard()) {
					if (key->code == gl2d::Keyboard::Key::Escape) {
						window.close();
					} else if (key->code == gl2d::Keyboard::Key::F11) {
						window.toggleFullscreen();
					}
				}
			} else if (const auto* resized = event->getIf<gl2d::Event::Resized>()) {
				/* The window's active view doesn't auto-follow a resize by design (see
				 * RenderWindow::setView), and contentLayer/glowingLayer are fixed-size offscreen
				 * targets -- both need to be brought back in step with the window, which a fullscreen
				 * switch resizes exactly like an ordinary one. A minimized window reports 0x0 (see
				 * RenderWindow::framebufferSizeCallback); skip that rather than fail the RenderTexture
				 * allocations for nothing. */
				if (resized->width > 0 && resized->height > 0) {
					window.setView(window.getDefaultView());

					width = static_cast<uint32_t>(resized->width);
					height = static_cast<uint32_t>(resized->height);
					windowSize = gl2d::Vec2(static_cast<float>(width), static_cast<float>(height));
					center = windowSize * 0.5f;

					contentLayer = std::make_unique<gl2d::RenderTexture>(width, height);
					glowingLayer = std::make_unique<gl2d::RenderTexture>(width, height);

					captionText.setPosition(center + gl2d::Vec2(0.0f, 10.0f));
					orb.setPosition(center + gl2d::Vec2(-380.0f, 120.0f));
					chip.setPosition(center + gl2d::Vec2(380.0f, 120.0f));
				}
			}
		}

		/* After the event loop: it is pollEvent that pumps GLFW, and so what feeds ImGui. */
		ui.newFrame();

		ImGui::Begin("gl2d imgui glow");

		ImGui::SeparatorText("scene");
		if (ImGui::InputText("sign text", &signString)) {
			signText.setString(signString);
		}
		ImGui::ColorEdit3("orb color", orbColor);
		ImGui::SliderFloat("orb radius", &orbRadius, 10.0f, 120.0f);
		ImGui::ColorEdit3("chip color", chipColor);
		ImGui::SliderFloat2("chip size", &chipSize.x, 20.0f, 260.0f);
		ImGui::ColorEdit3("page background", pageColor);

		ImGui::SeparatorText("glow");
		float blurRadius = glow.getBlurRadius();
		if (ImGui::SliderFloat("blur radius", &blurRadius, 0.0f, 24.0f)) {
			glow.setBlurRadius(blurRadius);
		}
		float intensity = glow.getIntensity();
		if (ImGui::SliderFloat("intensity", &intensity, 0.0f, 4.0f)) {
			glow.setIntensity(intensity);
		}
		if (ImGui::ColorEdit3("glow color", glowColor)) {
			glow.setGlowColor(gl2d::Color(static_cast<uint8_t>(glowColor[0] * 255.0f),
					static_cast<uint8_t>(glowColor[1] * 255.0f),
					static_cast<uint8_t>(glowColor[2] * 255.0f)));
		}
		ImGui::Checkbox("compare (glow off)", &compareBypass);

		ImGui::Text("%.1f FPS", static_cast<double>(ImGui::GetIO().Framerate));
		ImGui::End();

		/* The scene follows whatever the panel above just set -- nothing here reads ImGui state
		 * again, it only reacts to the plain gl2d/float variables the widgets wrote into. */
		signText.setOrigin(signText.getLocalBounds().getSize() * 0.5f);
		signText.setPosition(center + gl2d::Vec2(0.0f, -80.0f));

		orb.setRadius(orbRadius);
		orb.setOrigin(gl2d::Vec2(orbRadius, orbRadius));
		orb.setColor(gl2d::Color(static_cast<uint8_t>(orbColor[0] * 255.0f),
				static_cast<uint8_t>(orbColor[1] * 255.0f), static_cast<uint8_t>(orbColor[2] * 255.0f)));

		chip.setSize(chipSize);
		chip.setOrigin(chipSize * 0.5f);
		chip.setColor(gl2d::Color(static_cast<uint8_t>(chipColor[0] * 255.0f),
				static_cast<uint8_t>(chipColor[1] * 255.0f), static_cast<uint8_t>(chipColor[2] * 255.0f)));

		/* The content layer -- everything that should glow -- is cleared fully transparent, never
		 * with an opaque page color: GlowEffect derives the whole halo silhouette from this layer's
		 * alpha, so an opaque background here would make the "glow" a solid rectangle covering the
		 * whole window instead of following the text/shapes. */
		window.clear(*contentLayer, gl2d::Color(0, 0, 0, 0));
		window.draw(signText);
		window.draw(captionText);
		window.draw(orb);
		window.draw(chip);
		window.display(*contentLayer);

		if (!compareBypass) {
			glow.run(window, contentLayer->getTexture(), *glowingLayer);
		}

		const std::shared_ptr<gl2d::Texture2D>& resultTexture =
				compareBypass ? contentLayer->getTexture() : glowingLayer->getTexture();

		window.clear(gl2d::Color(static_cast<uint8_t>(pageColor[0] * 255.0f),
				static_cast<uint8_t>(pageColor[1] * 255.0f), static_cast<uint8_t>(pageColor[2] * 255.0f)));
		window.drawQuad(gl2d::Mat4::identity(), windowSize, gl2d::Color::WHITE, resultTexture, nullptr,
				gl2d::BlendMode::ALPHA);

		ui.render();
		window.display();
	}

	return 0;
}
