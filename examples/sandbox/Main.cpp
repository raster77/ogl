#include "gl2d/Gl2d.hpp"

#include <cmath>
#include <memory>
#include <optional>
#include <string>

static const char* METAL_TEXTURE_PATH = "assets/metal.jpg";
static const char* FLUCTUATION_FONT_PATH = "assets/Fluctuation.otf";

static const char* PULSE_FRAGMENT_SOURCE = R"(
#version 330 core

layout(location = 0) out vec4 o_Color;

in vec2 v_TexCoord;

uniform sampler2D u_Texture;
uniform float u_Time;

void main()
{
	vec3 pulse = vec3(0.5) + 0.5 * cos(u_Time + vec3(0.0, 2.094, 4.188));
	o_Color = vec4(pulse, 1.0) * texture(u_Texture, v_TexCoord);
}
)";

int main() {
	gl2d::WindowProps windowProps("gl2d sandbox", 1280, 720);
	gl2d::RenderWindow window(windowProps);
	window.setVSync(false);
	window.setFramerateLimit(60);

	gl2d::Vec2 center(static_cast<float>(window.getWidth()) / 2.0f, static_cast<float>(window.getHeight()) / 2.0f);

	gl2d::RectangleShape redSquare(gl2d::Vec2(160.0f, 160.0f));
	redSquare.setOrigin(gl2d::Vec2(80.0f, 80.0f));
	redSquare.setPosition(center);
	redSquare.setColor(gl2d::Color(230, 51, 76));

	gl2d::RectangleShape blueSquare(gl2d::Vec2(120.0f, 120.0f));
	blueSquare.setOrigin(gl2d::Vec2(60.0f, 60.0f));
	blueSquare.setColor(gl2d::Color(51, 153, 230));
	blueSquare.setOutlineColor(gl2d::Color(230, 230, 230));
	blueSquare.setOutlineThickness(4.0f);

	gl2d::CircleShape greenCircle(50.0f);
	greenCircle.setOrigin(gl2d::Vec2(50.0f, 50.0f));
	greenCircle.setColor(gl2d::Color(76, 230, 102));
	greenCircle.setOutlineColor(gl2d::Color(230, 230, 230));
	greenCircle.setOutlineThickness(4.0f);

	auto metalTexture = std::make_shared<gl2d::Texture2D>(METAL_TEXTURE_PATH);
	gl2d::Sprite metalSprite(metalTexture);
	metalSprite.setOrigin(gl2d::Vec2(static_cast<float>(metalTexture->getWidth()) / 2.0f,
			static_cast<float>(metalTexture->getHeight()) / 2.0f));
	metalSprite.setPosition(gl2d::Vec2(center.x - 220.0f, center.y));
	metalSprite.setScale(gl2d::Vec2(0.25f, 0.25f));

	auto fluctuationFont = std::make_shared<gl2d::Font>(FLUCTUATION_FONT_PATH);
	gl2d::Text titleText(fluctuationFont, "gl2d sandbox", 48.0f);
	titleText.setColor(gl2d::Color(230, 230, 230));
	titleText.setPosition(gl2d::Vec2(40.0f, 30.0f));

	const float FPS_TEXT_MARGIN = 30.0f;
	gl2d::Text fpsText(fluctuationFont, "FPS: --", 24.0f);
	fpsText.setColor(gl2d::Color(230, 230, 230));
	fpsText.setPosition(gl2d::Vec2(
			static_cast<float>(window.getWidth()) - fpsText.getLocalBounds().width - FPS_TEXT_MARGIN,
			FPS_TEXT_MARGIN));

	auto pulseShader = std::make_shared<gl2d::Shader>(gl2d::RenderWindow::getDefaultVertexSource(),
			PULSE_FRAGMENT_SOURCE);

	gl2d::PrimitiveArray debugLine(gl2d::PrimitiveType::Lines);
	debugLine.append(gl2d::Vertex(gl2d::Vec2(0.0f, 0.0f), gl2d::Color::YELLOW));
	debugLine.append(gl2d::Vertex(gl2d::Vec2(window.getWidth() * 1.0f, window.getHeight() * 1.0f),
			gl2d::Color::YELLOW));

	gl2d::PrimitiveArray debugTriangle(gl2d::PrimitiveType::TriangleFan);
	debugTriangle.append(gl2d::Vertex(gl2d::Vec2(0.0f, -40.0f), gl2d::Color::CYAN));
	debugTriangle.append(gl2d::Vertex(gl2d::Vec2(-35.0f, 30.0f), gl2d::Color::MAGENTA));
	debugTriangle.append(gl2d::Vertex(gl2d::Vec2(35.0f, 30.0f), gl2d::Color(255, 200, 0)));
	debugTriangle.setPosition(gl2d::Vec2(center.x - 220.0f, center.y - 180.0f));

	gl2d::Clock appClock;
	float previousTime = 0.0f;
	float fpsAccumulator = 0.0f;
	int fpsFrameCount = 0;

	while (!window.shouldClose()) {
		while (std::optional<gl2d::Event> event = window.pollEvent()) {
			if (event->is<gl2d::Event::Closed>()) {
				window.close();
			} else if (const auto* key = event->getIf<gl2d::Event::KeyPressed>()) {
				if (key->code == gl2d::Keyboard::Key::Escape) {
					window.close();
				} else if (key->code == gl2d::Keyboard::Key::F11) {
					window.toggleFullscreen();
				}
			} else if (const auto* resized = event->getIf<gl2d::Event::Resized>()) {
				/* The active view doesn't auto-follow a resize by design (see
				 * RenderWindow::setView) -- without this, center-anchored shapes and the FPS text
				 * (positioned from window.getWidth()) drift outside the still-1280x720 view once
				 * fullscreen changes the framebuffer size, most visibly the FPS text landing past
				 * the view's right edge and disappearing. */
				if (resized->width > 0 && resized->height > 0) {
					window.setView(window.getDefaultView());
					center = gl2d::Vec2(static_cast<float>(resized->width) / 2.0f,
							static_cast<float>(resized->height) / 2.0f);
					redSquare.setPosition(center);
				}
			}
		}

		float time = appClock.getElapsedTime().asSeconds();
		float deltaTime = time - previousTime;
		previousTime = time;

		/* Averaged over a short window rather than shown per-frame, since an instantaneous 1/dt
		 * jitters even when the frame rate itself is stable. */
		fpsAccumulator += deltaTime;
		fpsFrameCount++;
		if (fpsAccumulator >= 0.5f) {
			int fps = static_cast<int>(std::round(static_cast<float>(fpsFrameCount) / fpsAccumulator));
			fpsText.setString("FPS: " + std::to_string(fps));
			fpsText.setPosition(gl2d::Vec2(
					static_cast<float>(window.getWidth()) - fpsText.getLocalBounds().width - FPS_TEXT_MARGIN,
					FPS_TEXT_MARGIN));

			fpsAccumulator = 0.0f;
			fpsFrameCount = 0;
		}

		blueSquare.setPosition(gl2d::Vec2(center.x + 220.0f, center.y));
		blueSquare.setRotation(time * 45.0f);

		greenCircle.setPosition(gl2d::Vec2(center.x + std::sin(time) * 300.0f, center.y + 220.0f));

		window.clear(gl2d::Color(26, 26, 33));

		pulseShader->bind();
		pulseShader->setFloat("u_Time", time);
		window.draw(redSquare, pulseShader);
		window.draw(blueSquare);
		window.draw(greenCircle);
		window.draw(metalSprite);
		window.draw(titleText);
		window.draw(fpsText);
		window.draw(debugLine);
		window.draw(debugTriangle);

		window.display();
	}

	return 0;
}
