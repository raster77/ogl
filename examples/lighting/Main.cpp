#include "gl2d/Gl2d.hpp"

#include "imgui.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

/*
 * Demonstrates gl2d::LightLayer / gl2d::Light: 2D lighting through a light map, tuned live from an
 * ImGui panel (gl2d::ImGuiLayer).
 *
 * The scene -- a tiled floor, a few colored shapes and a caption -- is drawn with the engine's
 * ordinary shapes and default shader, with no idea it is lit, into a PostProcessChain. The chain's
 * one effect, a LightingEffect, renders the LightLayer's floating-point light map (the ambient color,
 * plus every light added on top of it) and multiplies it onto the scene in a shader. Because that
 * product is computed in float, a light brighter than 1 *brightens* the scene past its own colors
 * (LightLayer::composite, a blend, could only darken it). The UI is drawn after the chain, so it
 * stays unlit.
 *
 * Shadows: the crate, the pillar and the orb are also gl2d::Occluders, each parented to the shape it
 * stands for (same local points), so they follow it with no other wiring. Every light casts shadows
 * from them unless its "casts shadows" box is off, and a slider softens them per light. An occluder's
 * "dark body" box darkens its own area too (a wall seen from above), instead of only the region
 * behind it.
 *
 * Lights: a white one following the mouse, a warm and a cold one orbiting the middle of the
 * window, and a spot light sweeping the floor from the top-left corner. Each one has its own section
 * in the panel (on/off, color, intensity, radius, fall-off, cone), and an "animated" box: ticked, the
 * light moves by itself; unticked, its position (and a spot's direction) is yours to set.
 *
 * Keys (ignored while a panel widget has the keyboard):
 *   Space (hold) compare: show the scene without lighting
 *   M            show the light map itself
 *   H            toggle the panel
 *   F11          toggle fullscreen
 *   Escape       quit
 */

/**
 * @brief One light and what the panel holds about it.
 *
 * `color` mirrors the light's color as floats, since `ImGui::ColorEdit3` edits those; `animated` is
 * whether the example's own motion code drives the light's position (or, for the spot, rotation).
 */
struct LightControl {
	const char* name;
	gl2d::Light* light;
	bool enabled = true;
	bool animated = true;
	bool castShadows = true;
	float color[3] = { 1.0f, 1.0f, 1.0f };
};

/**
 * @brief Builds a control for a light, seeding the color mirror from the light itself.
 */
static LightControl makeControl(const char* name, gl2d::Light& light) {
	LightControl control{ name, &light };
	const gl2d::Color& color = light.getColor();
	control.color[0] = static_cast<float>(color.r) / 255.0f;
	control.color[1] = static_cast<float>(color.g) / 255.0f;
	control.color[2] = static_cast<float>(color.b) / 255.0f;
	return control;
}

static uint8_t toByte(float value) {
	return static_cast<uint8_t>(std::clamp(value, 0.0f, 1.0f) * 255.0f + 0.5f);
}

/**
 * @brief Draws one light's section of the panel and applies the edits to the light and the layer.
 *
 * @param control The light and its panel state.
 * @param lighting Layer the light is added to / removed from by the "enabled" box.
 * @param isSpot Whether to show the cone and direction widgets.
 */
static void drawLightControls(LightControl& control, gl2d::LightLayer& lighting, bool isSpot) {
	gl2d::Light& light = *control.light;

	ImGui::PushID(control.name);
	if (ImGui::CollapsingHeader(control.name, ImGuiTreeNodeFlags_DefaultOpen)) {
		if (ImGui::Checkbox("enabled", &control.enabled)) {
			if (control.enabled) {
				lighting.addLight(light);
			} else {
				lighting.removeLight(light);
			}
		}
		ImGui::SameLine();
		ImGui::Checkbox("animated", &control.animated);
		ImGui::SameLine();
		if (ImGui::Checkbox("casts shadows", &control.castShadows)) {
			light.setCastShadows(control.castShadows);
		}

		/* In light-map pixels: 0 is a hard edge, above it the shadow fades over about that distance. */
		float softness = light.getShadowSoftness();
		ImGui::BeginDisabled(!control.castShadows);
		if (ImGui::SliderFloat("shadow softness", &softness, 0.0f, 40.0f, "%.0f px")) {
			light.setShadowSoftness(softness);
		}
		ImGui::EndDisabled();

		if (ImGui::ColorEdit3("color", control.color)) {
			light.setColor(gl2d::Color(toByte(control.color[0]), toByte(control.color[1]),
					toByte(control.color[2])));
		}

		float intensity = light.getIntensity();
		if (ImGui::SliderFloat("intensity", &intensity, 0.0f, 4.0f)) {
			light.setIntensity(intensity);
		}

		float radius = light.getRadius();
		if (ImGui::SliderFloat("radius", &radius, 10.0f, 1200.0f)) {
			light.setRadius(radius);
		}

		float falloff = light.getFalloff();
		if (ImGui::SliderFloat("falloff", &falloff, 0.1f, 6.0f)) {
			light.setFalloff(falloff);
		}

		if (isSpot) {
			float cone = light.getConeAngle();
			if (ImGui::SliderFloat("cone angle", &cone, 1.0f, 360.0f)) {
				light.setConeAngle(cone);
			}

			float softness = light.getConeSoftness();
			if (ImGui::SliderFloat("cone softness", &softness, 0.0f, 1.0f)) {
				light.setConeSoftness(softness);
			}

			/* Only meaningful once the example stops turning the spot itself. */
			ImGui::BeginDisabled(control.animated);
			float rotation = light.getRotation();
			if (ImGui::SliderFloat("direction", &rotation, -180.0f, 180.0f)) {
				light.setRotation(rotation);
			}
			ImGui::EndDisabled();
		}

		ImGui::BeginDisabled(control.animated);
		float position[2] = { light.getPosition().x, light.getPosition().y };
		if (ImGui::DragFloat2("position", position, 1.0f)) {
			light.setPosition(gl2d::Vec2(position[0], position[1]));
		}
		ImGui::EndDisabled();
	}
	ImGui::PopID();
}

int main() {
	gl2d::WindowProps windowProps("gl2d lighting", 1280, 720);
	gl2d::RenderWindow window(windowProps);

	/* Constructed after the window (GLFW callback chaining) and declared after it, so destroyed
	 * before it: the ImGui backends must shut down while the GL context is still alive. */
	gl2d::ImGuiLayer ui(window);

	uint32_t width = static_cast<uint32_t>(window.getWidth());
	uint32_t height = static_cast<uint32_t>(window.getHeight());
	gl2d::Vec2 windowSize(static_cast<float>(width), static_cast<float>(height));

	gl2d::LightLayer lighting(width, height);
	float ambient[3] = { 0.12f, 0.12f, 0.17f }; /* a slightly cool night */
	float exposure = 1.0f;

	gl2d::PostProcessChain chain(window, width, height);
	auto lightingEffect = std::make_shared<gl2d::LightingEffect>(lighting);

	auto font = std::make_shared<gl2d::Font>("assets/Roboto-Regular.ttf");

	/* The floor: a checkerboard drawn as one rectangle per tile. */
	const float tileSize = 80.0f;
	gl2d::RectangleShape tile(gl2d::Vec2(tileSize, tileSize));

	gl2d::CircleShape orb(60.0f);
	orb.setOrigin(gl2d::Vec2(60.0f, 60.0f));
	orb.setColor(gl2d::Color(230, 230, 230));

	gl2d::RectangleShape crate(gl2d::Vec2(140.0f, 140.0f));
	crate.setOrigin(gl2d::Vec2(70.0f, 70.0f));
	crate.setColor(gl2d::Color(200, 150, 90));

	gl2d::ConvexShape pillar;
	pillar.setPointCount(6);
	for (std::size_t i = 0; i < 6; ++i) {
		float angle = static_cast<float>(i) * 3.14159265f / 3.0f;
		pillar.setPoint(i, gl2d::Vec2(std::cos(angle), std::sin(angle)) * 70.0f);
	}
	pillar.setColor(gl2d::Color(140, 160, 220));

	gl2d::Text caption(font, "2D lighting: light map, additive lights, multiplied onto the scene", 24.0f);
	caption.setColor(gl2d::Color::WHITE);

	gl2d::Light mouseLight(260.0f, gl2d::Color::WHITE);
	mouseLight.setIntensity(1.6f);

	gl2d::Light warm(300.0f, gl2d::Color(255, 150, 60));
	gl2d::Light cold(300.0f, gl2d::Color(70, 150, 255));

	gl2d::Light spot(700.0f, gl2d::Color(255, 240, 200));
	spot.setConeAngle(40.0f);
	spot.setConeSoftness(0.4f);
	spot.setFalloff(1.2f);
	spot.setPosition(gl2d::Vec2(60.0f, 60.0f));

	/* The occluders share their shape's local geometry and are parented to it, so a shape that moves
	 * or is repositioned by layout() takes its occluder along. */
	gl2d::Occluder orbShadow;
	orbShadow.setAsRegularPolygon(gl2d::Vec2(60.0f, 60.0f), 60.0f, 24);
	orbShadow.setParent(&orb);

	gl2d::Occluder crateShadow;
	crateShadow.setAsRectangle(gl2d::Vec2(140.0f, 140.0f));
	crateShadow.setParent(&crate);

	gl2d::Occluder pillarShadow(6);
	for (std::size_t i = 0; i < 6; ++i) {
		pillarShadow.setPoint(i, pillar.getPoint(i));
	}
	pillarShadow.setParent(&pillar);

	lighting.addOccluder(orbShadow);
	lighting.addOccluder(crateShadow);
	lighting.addOccluder(pillarShadow);

	lighting.addLight(mouseLight);
	lighting.addLight(warm);
	lighting.addLight(cold);
	lighting.addLight(spot);

	/* The pointers stay valid: the lights above are never moved in memory. */
	LightControl mouseControl = makeControl("mouse light", mouseLight);
	LightControl warmControl = makeControl("warm orbit", warm);
	LightControl coldControl = makeControl("cold orbit", cold);
	LightControl spotControl = makeControl("spot", spot);

	bool lightingOn = true;
	bool shadowsOn = true;
	bool darkBodies = false;
	bool showLightMap = false;
	bool panelVisible = true;
	float time = 0.0f;

	/* Positions that depend on the window size, in one place so a resize can redo them. */
	auto layout = [&]() {
		orb.setPosition(windowSize * 0.5f + gl2d::Vec2(-260.0f, 40.0f));
		crate.setPosition(windowSize * 0.5f + gl2d::Vec2(240.0f, -60.0f));
		pillar.setPosition(windowSize * 0.5f + gl2d::Vec2(60.0f, 170.0f));
		caption.setPosition(gl2d::Vec2(40.0f, windowSize.y * 0.5f - 200.0f));
	};
	layout();

	gl2d::Clock clock;
	while (!window.shouldClose()) {
		while (std::optional<gl2d::Event> event = window.pollEvent()) {
			if (event->is<gl2d::Event::Closed>()) {
				window.close();
			} else if (const auto* key = event->getIf<gl2d::Event::KeyPressed>()) {
				if (key->code == gl2d::Keyboard::Key::Escape) {
					window.close();
				} else if (key->code == gl2d::Keyboard::Key::F11) {
					window.toggleFullscreen();
				} else if (!ui.wantsKeyboard()) {
					if (key->code == gl2d::Keyboard::Key::H) {
						panelVisible = !panelVisible;
					} else if (key->code == gl2d::Keyboard::Key::M) {
						showLightMap = !showLightMap;
					}
				}
			} else if (const auto* resized = event->getIf<gl2d::Event::Resized>()) {
				/* A minimized window reports 0x0; LightLayer::resize ignores it, and the default view
				 * only needs bringing back in step with a real size. */
				if (resized->width > 0 && resized->height > 0) {
					window.setView(window.getDefaultView());
					width = static_cast<uint32_t>(resized->width);
					height = static_cast<uint32_t>(resized->height);
					windowSize = gl2d::Vec2(static_cast<float>(width), static_cast<float>(height));
					lighting.resize(width, height);
					chain.resize(width, height);
					layout();
				}
			}
		}

		float dt = clock.restart().asSeconds();
		time += dt;

		/* After the event loop: it is pollEvent that pumps GLFW, and so what feeds ImGui. */
		ui.newFrame();

		bool compareBypass = !ui.wantsKeyboard()
				&& gl2d::Keyboard::isKeyPressed(window, gl2d::Keyboard::Key::Space);

		if (panelVisible) {
			ImGui::SetNextWindowPos(ImVec2(12.0f, 12.0f), ImGuiCond_FirstUseEver);
			ImGui::SetNextWindowSize(ImVec2(380.0f, 640.0f), ImGuiCond_FirstUseEver);
			ImGui::Begin("lighting", &panelVisible);

			ImGui::Checkbox("lighting on", &lightingOn);
			ImGui::SameLine();
			ImGui::Checkbox("show light map", &showLightMap);
			if (ImGui::Checkbox("shadows", &shadowsOn)) {
				if (shadowsOn) {
					lighting.addOccluder(orbShadow);
					lighting.addOccluder(crateShadow);
					lighting.addOccluder(pillarShadow);
				} else {
					lighting.clearOccluders();
				}
			}
			ImGui::SameLine();
			if (ImGui::Checkbox("dark bodies", &darkBodies)) {
				orbShadow.setBlocksBody(darkBodies);
				crateShadow.setBlocksBody(darkBodies);
				pillarShadow.setBlocksBody(darkBodies);
			}
			ImGui::ColorEdit3("ambient", ambient);
			ImGui::SliderFloat("exposure", &exposure, 0.0f, 4.0f);
			ImGui::TextDisabled("exposure above 1 brightens the scene past its own colors");
			ImGui::Separator();

			drawLightControls(mouseControl, lighting, false);
			drawLightControls(warmControl, lighting, false);
			drawLightControls(coldControl, lighting, false);
			drawLightControls(spotControl, lighting, true);

			ImGui::Separator();
			ImGui::TextDisabled("Space (hold): compare   M: light map   H: panel   F11: fullscreen");
			ImGui::Text("%.1f FPS", static_cast<double>(ImGui::GetIO().Framerate));
			ImGui::End();
		}

		lighting.setAmbientColor(gl2d::Color(toByte(ambient[0]), toByte(ambient[1]), toByte(ambient[2])));
		lightingEffect->setExposure(exposure);

		gl2d::Vec2 center = windowSize * 0.5f;
		/* A press on a panel widget must not drag the mouse light along with it. */
		if (mouseControl.animated && !ui.wantsMouse()) {
			mouseLight.setPosition(gl2d::Mouse::getPosition(window));
		}
		if (warmControl.animated) {
			warm.setPosition(center + gl2d::Vec2(std::cos(time * 0.7f), std::sin(time * 0.9f)) * 330.0f);
		}
		if (coldControl.animated) {
			cold.setPosition(center + gl2d::Vec2(std::cos(time * 0.5f + 2.0f), std::sin(time * 1.1f)) * 330.0f);
		}
		if (spotControl.animated) {
			spot.setRotation(35.0f + 30.0f * std::sin(time * 0.8f));
		}

		/* The scene goes into the chain's scene target; the chain, not the window, is cleared. */
		chain.clear(gl2d::Color(60, 62, 70));

		/* The scene, lit by nothing it knows about. */
		for (float y = 0.0f; y < windowSize.y; y += tileSize) {
			for (float x = 0.0f; x < windowSize.x; x += tileSize) {
				bool dark = (static_cast<int>(x / tileSize) + static_cast<int>(y / tileSize)) % 2 == 0;
				tile.setColor(dark ? gl2d::Color(120, 124, 134) : gl2d::Color(165, 168, 178));
				tile.setPosition(gl2d::Vec2(x, y));
				window.draw(tile);
			}
		}
		window.draw(orb);
		window.draw(crate);
		window.draw(pillar);
		window.draw(caption);

		bool lit = lightingOn && !compareBypass;
		chain.clearEffects();
		if (lit) {
			chain.addEffect(lightingEffect);
		}
		chain.display();

		/* The light map was rendered inside display(); it is a float texture, shown here clamped by
		 * the window's 8-bit framebuffer. */
		if (showLightMap && lit) {
			window.drawQuad(gl2d::Mat4::identity(), windowSize, gl2d::Color::WHITE,
					lighting.getLightMap(), nullptr, gl2d::BlendMode::NONE);
		}

		/* After the chain: the UI is not lit. */
		ui.render();
		window.display();
	}

	return 0;
}
