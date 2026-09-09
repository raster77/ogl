#include "gl2d/Gl2d.hpp"

#include <cmath>
#include <cstdint>
#include <memory>
#include <optional>

/*
 * Renders a small scene off-screen into a RenderTexture, then samples that one texture twice:
 * once through a full-window post-process shader (vignette + scanlines), and once as a small
 * unprocessed thumbnail in the corner, like a minimap. The same RenderTexture backs both --
 * only the RenderTexture is scene-sized, which is why it is created before the resolution is
 * known and used to size the full-screen sprite instead of the other way around.
 *
 * This hand-rolls exactly one post-process pass. Chaining several (blur, bloom, color grading, ...)
 * is what gl2d::PostProcessChain is for -- see examples/postprocess and post-processing.md.
 */
static const char* POST_PROCESS_FRAGMENT_SOURCE = R"(
#version 330 core

layout(location = 0) out vec4 o_Color;

in vec4 v_Color;
in vec2 v_TexCoord;

uniform sampler2D u_Texture;
uniform float u_Time;

void main()
{
	vec4 sceneColor = texture(u_Texture, v_TexCoord) * v_Color;

	vec2 fromCenter = v_TexCoord - vec2(0.5);
	float vignette = smoothstep(0.75, 0.25, length(fromCenter));

	float scanline = 0.9 + 0.1 * sin(v_TexCoord.y * 400.0 - u_Time * 6.0);

	o_Color = vec4(sceneColor.rgb * vignette * scanline, sceneColor.a);
}
)";

int main() {
	gl2d::WindowProps windowProps("gl2d render texture", 1280, 720);
	gl2d::RenderWindow window(windowProps);

	gl2d::Vec2 windowSize(static_cast<float>(window.getWidth()), static_cast<float>(window.getHeight()));
	gl2d::Vec2 center = windowSize * 0.5f;

	/* Window-sized, so the full-screen sprite below fills the window exactly. Kept in a unique_ptr --
	 * RenderTexture has neither copy nor move -- so a resize (a fullscreen switch included) can
	 * replace it with one matching the new size instead of leaving the old resolution stretched or
	 * letterboxed. */
	auto sceneTexture = std::make_unique<gl2d::RenderTexture>(static_cast<uint32_t>(windowSize.x),
			static_cast<uint32_t>(windowSize.y));

	auto postProcessShader = std::make_shared<gl2d::Shader>(gl2d::RenderWindow::getDefaultVertexSource(),
			POST_PROCESS_FRAGMENT_SOURCE);

	gl2d::Sprite fullScreenSprite(sceneTexture->getTexture());

	gl2d::Sprite minimapSprite(sceneTexture->getTexture());
	minimapSprite.setScale(gl2d::Vec2(0.2f, 0.2f));
	minimapSprite.setPosition(gl2d::Vec2(20.0f, 20.0f));

	gl2d::RectangleShape square(gl2d::Vec2(140.0f, 140.0f));
	square.setOrigin(gl2d::Vec2(70.0f, 70.0f));
	square.setPosition(center);
	square.setColor(gl2d::Color(230, 90, 60));

	gl2d::CircleShape orbiter(40.0f);
	orbiter.setOrigin(gl2d::Vec2(40.0f, 40.0f));
	orbiter.setColor(gl2d::Color(80, 200, 230));

	gl2d::Clock appClock;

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
				 * RenderWindow::setView), and sceneTexture is a fixed-size offscreen target -- both
				 * need to be brought back in step with the window, which a fullscreen switch resizes
				 * exactly like an ordinary one. A minimized window reports 0x0 (see
				 * RenderWindow::framebufferSizeCallback); skip that rather than fail the
				 * RenderTexture allocation for nothing. */
				if (resized->width > 0 && resized->height > 0) {
					window.setView(window.getDefaultView());

					windowSize = gl2d::Vec2(static_cast<float>(resized->width),
							static_cast<float>(resized->height));
					center = windowSize * 0.5f;

					sceneTexture = std::make_unique<gl2d::RenderTexture>(
							static_cast<uint32_t>(windowSize.x), static_cast<uint32_t>(windowSize.y));
					fullScreenSprite.setTexture(sceneTexture->getTexture());
					minimapSprite.setTexture(sceneTexture->getTexture());

					square.setPosition(center);
				}
			}
		}

		float time = appClock.getElapsedTime().asSeconds();

		square.setRotation(time * 20.0f);
		orbiter.setPosition(center + gl2d::Vec2(std::cos(time), std::sin(time)) * 220.0f);

		/* The scene, drawn off-screen. */
		window.clear(*sceneTexture, gl2d::Color(20, 20, 28));
		window.draw(square);
		window.draw(orbiter);
		window.display(*sceneTexture);

		/* Presented through a post-process pass, plus a raw thumbnail sampling the same texture. */
		window.clear(gl2d::Color::BLACK);

		postProcessShader->bind();
		postProcessShader->setFloat("u_Time", time);
		window.draw(fullScreenSprite, postProcessShader);

		window.draw(minimapSprite);

		window.display();
	}

	return 0;
}
