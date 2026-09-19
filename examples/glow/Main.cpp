#include "gl2d/Gl2d.hpp"

#include <algorithm>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>

/*
 * Demonstrates gl2d::GlowEffect, run directly (its public run(), not through a
 * PostProcessChain -- see the class docs for why both exist).
 *
 * The neon sign text and the two shapes are drawn once per frame into contentLayer, an offscreen
 * RenderTexture cleared fully transparent -- not into the window. GlowEffect only ever reads that
 * layer's alpha channel, so it never needs to know about (or punch a hole in) the dark page
 * background: glow.run() writes a blurred, tinted, additively-composited halo on top of the
 * content into glowingLayer, still with a transparent surround, which is then drawn as one
 * ordinary alpha-blended quad on top of the window's own background -- the same two-step "render
 * the thing that should glow on its own, then composite" split examples/dropshadow/Main.cpp uses
 * for its shadow, with the composite additive here instead of "source over".
 *
 * Because the halo comes from real per-pixel alpha rather than a shape's bounding box, the orb
 * glows as a circle and the text glows glyph by glyph, not as a solid rectangle.
 *
 * Controls:
 *   [ / ]        halo blur radius (how far the glow spreads)
 *   - / =        halo intensity (how strongly it is added back)
 *   1 / 2 / 3 / 4  glow color: cyan / magenta / amber / white
 *   Space (hold) compare: show the content layer without its glow
 *   H            toggle this help overlay
 *   F11          toggle fullscreen
 *   Escape       quit
 */

int main() {
	gl2d::WindowProps windowProps("gl2d glow", 1280, 720);
	gl2d::RenderWindow window(windowProps);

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

	gl2d::Text signText(font, "GL2D", 140.0f);
	signText.setColor(gl2d::Color::WHITE);
	gl2d::Vec2 signBounds = signText.getLocalBounds().getSize();
	signText.setOrigin(signBounds * 0.5f);
	signText.setPosition(center + gl2d::Vec2(0.0f, -80.0f));

	gl2d::Text captionText(font, "additive halo from a single source's alpha", 22.0f);
	captionText.setColor(gl2d::Color::WHITE);
	gl2d::Vec2 captionBounds = captionText.getLocalBounds().getSize();
	captionText.setOrigin(captionBounds * 0.5f);
	captionText.setPosition(center + gl2d::Vec2(0.0f, 10.0f));

	const float orbRadius = 55.0f;
	gl2d::CircleShape orb(orbRadius);
	orb.setOrigin(gl2d::Vec2(orbRadius, orbRadius));
	orb.setPosition(center + gl2d::Vec2(-380.0f, 120.0f));
	orb.setColor(gl2d::Color::WHITE);

	const gl2d::Vec2 chipSize(140.0f, 70.0f);
	gl2d::RectangleShape chip(chipSize);
	chip.setOrigin(chipSize * 0.5f);
	chip.setPosition(center + gl2d::Vec2(380.0f, 120.0f));
	chip.setColor(gl2d::Color::WHITE);

	gl2d::RectangleShape helpBackdrop(windowSize);
	helpBackdrop.setColor(gl2d::Color(30, 30, 30, 200));

	gl2d::Text helpText(font,
			"Controls\n"
			"\n"
			"[ / ]    Blur radius (spread)\n"
			"- / =    Intensity\n"
			"1/2/3/4  Glow color (cyan/magenta/amber/white)\n"
			"Space    Hold: compare (no glow)\n"
			"H        Toggle this help\n"
			"F11      Toggle fullscreen\n"
			"Escape   Quit",
			22.0f);
	helpText.setPosition(gl2d::Vec2(40.0f, 30.0f));
	helpText.setColor(gl2d::Color::WHITE);

	gl2d::Text status(font, "", 18.0f);
	status.setPosition(gl2d::Vec2(40.0f, static_cast<float>(height) - 40.0f));
	status.setColor(gl2d::Color(210, 210, 215));

	bool helpVisible = true;
	bool compareBypass = false;

	gl2d::Clock clock;
	while (!window.shouldClose()) {
		while (std::optional<gl2d::Event> event = window.pollEvent()) {
			if (event->is<gl2d::Event::Closed>()) {
				window.close();
			} else if (const auto* key = event->getIf<gl2d::Event::KeyPressed>()) {
				if (key->code == gl2d::Keyboard::Key::Escape) {
					window.close();
				} else if (key->code == gl2d::Keyboard::Key::H) {
					helpVisible = !helpVisible;
				} else if (key->code == gl2d::Keyboard::Key::F11) {
					window.toggleFullscreen();
				} else if (key->code == gl2d::Keyboard::Key::Num1) {
					glow.setGlowColor(gl2d::Color(80, 220, 255));
				} else if (key->code == gl2d::Keyboard::Key::Num2) {
					glow.setGlowColor(gl2d::Color(230, 60, 230));
				} else if (key->code == gl2d::Keyboard::Key::Num3) {
					glow.setGlowColor(gl2d::Color(255, 170, 40));
				} else if (key->code == gl2d::Keyboard::Key::Num4) {
					glow.setGlowColor(gl2d::Color::WHITE);
				}
			} else if (const auto* resized = event->getIf<gl2d::Event::Resized>()) {
				/* The window's active view doesn't auto-follow a resize by design (see
				 * RenderWindow::setView), and contentLayer/glowingLayer are fixed-size offscreen
				 * targets -- both need to be brought back in step with the window, which a
				 * fullscreen switch resizes exactly like an ordinary one. A minimized window reports
				 * 0x0 (see RenderWindow::framebufferSizeCallback); skip that rather than fail the
				 * RenderTexture allocations for nothing. */
				if (resized->width > 0 && resized->height > 0) {
					window.setView(window.getDefaultView());

					width = static_cast<uint32_t>(resized->width);
					height = static_cast<uint32_t>(resized->height);
					windowSize = gl2d::Vec2(static_cast<float>(width), static_cast<float>(height));
					center = windowSize * 0.5f;

					contentLayer = std::make_unique<gl2d::RenderTexture>(width, height);
					glowingLayer = std::make_unique<gl2d::RenderTexture>(width, height);

					signText.setPosition(center + gl2d::Vec2(0.0f, -80.0f));
					captionText.setPosition(center + gl2d::Vec2(0.0f, 10.0f));
					orb.setPosition(center + gl2d::Vec2(-380.0f, 120.0f));
					chip.setPosition(center + gl2d::Vec2(380.0f, 120.0f));

					helpBackdrop.setSize(windowSize);
					status.setPosition(gl2d::Vec2(40.0f, windowSize.y - 40.0f));
				}
			}
		}

		float dt = clock.restart().asSeconds();
		compareBypass = gl2d::Keyboard::isKeyPressed(window, gl2d::Keyboard::Key::Space);

		float blurRadius = glow.getBlurRadius();
		const float blurSpeed = 12.0f;
		if (gl2d::Keyboard::isKeyPressed(window, gl2d::Keyboard::Key::LBracket)) {
			blurRadius = std::max(0.0f, blurRadius - blurSpeed * dt);
		}
		if (gl2d::Keyboard::isKeyPressed(window, gl2d::Keyboard::Key::RBracket)) {
			blurRadius += blurSpeed * dt;
		}
		glow.setBlurRadius(blurRadius);

		float intensity = glow.getIntensity();
		const float intensitySpeed = 1.5f;
		if (gl2d::Keyboard::isKeyPressed(window, gl2d::Keyboard::Key::Hyphen)) {
			intensity = std::max(0.0f, intensity - intensitySpeed * dt);
		}
		if (gl2d::Keyboard::isKeyPressed(window, gl2d::Keyboard::Key::Equal)) {
			intensity += intensitySpeed * dt;
		}
		glow.setIntensity(intensity);

		status.setString("blur " + std::to_string(static_cast<int>(blurRadius)) + "px   intensity "
				+ std::to_string(intensity).substr(0, 4)
				+ (compareBypass ? "   [comparing: glow off]" : ""));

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

		window.clear(gl2d::Color(12, 12, 16));
		window.drawQuad(gl2d::Mat4::identity(), windowSize, gl2d::Color::WHITE, resultTexture, nullptr,
				gl2d::BlendMode::ALPHA);

		if (helpVisible) {
			window.draw(helpBackdrop);
			window.draw(helpText);
		}
		window.draw(status);

		window.display();
	}

	return 0;
}
