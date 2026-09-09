#include "gl2d/Gl2d.hpp"

#include <algorithm>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>

/*
 * Demonstrates gl2d::DropShadowEffect, run directly (its public run(), not through a
 * PostProcessChain -- see the class docs for why both exist).
 *
 * The card, the badge and the caption are drawn once per frame into contentLayer, an offscreen
 * RenderTexture cleared fully transparent -- not into the window. DropShadowEffect only ever reads
 * that layer's alpha channel, so it never needs to know about (or punch a hole in) the page
 * background: dropShadow.run() writes an offset/blurred/tinted shadow behind the content into
 * shadowedLayer, still with a transparent surround, which is then drawn as one ordinary
 * alpha-blended quad on top of the window's own background -- the same two-step "render the thing
 * that needs a shadow on its own, then composite" split a game would use for a UI panel or a
 * billboarded sprite, as opposed to shadowing an entire already-opaque scene.
 *
 * Because the shadow comes from real per-pixel alpha rather than a shape's bounding box, the round
 * badge casts a round shadow -- unlike Canvas::drawImage's shadowBlur/shadowColor, which (per
 * canvas.txt) always projects its destination rectangle, hole or no hole.
 *
 * Controls:
 *   Arrow keys   shadow offset (held, moves continuously)
 *   [ / ]        shadow blur radius
 *   1 / 2 / 3    shadow color: black / navy / crimson
 *   Space (hold) compare: show the content layer without its shadow
 *   H            toggle this help overlay
 *   F11          toggle fullscreen
 *   Escape       quit
 */

int main() {
	gl2d::WindowProps windowProps("gl2d drop shadow", 1280, 720);
	gl2d::RenderWindow window(windowProps);

	uint32_t width = static_cast<uint32_t>(window.getWidth());
	uint32_t height = static_cast<uint32_t>(window.getHeight());

	/* Window-sized, so the full-screen quad below fills the window exactly. Kept in unique_ptrs --
	 * RenderTexture has neither copy nor move -- so a resize (a fullscreen switch included) can
	 * replace them with ones matching the new size instead of leaving the old resolution stretched
	 * or letterboxed. */
	auto contentLayer = std::make_unique<gl2d::RenderTexture>(width, height);
	auto shadowedLayer = std::make_unique<gl2d::RenderTexture>(width, height);

	gl2d::DropShadowEffect dropShadow(gl2d::Vec2(10.0f, 10.0f), 6.0f, gl2d::Color(0, 0, 0, 200));

	auto font = std::make_shared<gl2d::Font>("assets/Roboto-Regular.ttf");

	gl2d::Vec2 windowSize(static_cast<float>(width), static_cast<float>(height));
	gl2d::Vec2 center = windowSize * 0.5f;

	const gl2d::Vec2 cardSize(420.0f, 280.0f);
	gl2d::Vec2 cardCenter = center + gl2d::Vec2(-150.0f, 0.0f);
	gl2d::Vec2 cardTopLeft = cardCenter - cardSize * 0.5f;

	gl2d::RectangleShape card(cardSize);
	card.setOrigin(cardSize * 0.5f);
	card.setPosition(cardCenter);
	card.setColor(gl2d::Color(250, 248, 240));

	const float badgeRadius = 80.0f;
	gl2d::Vec2 badgeCenter = center + gl2d::Vec2(300.0f, 0.0f);

	gl2d::CircleShape badge(badgeRadius);
	badge.setOrigin(gl2d::Vec2(badgeRadius, badgeRadius));
	badge.setPosition(badgeCenter);
	badge.setColor(gl2d::Color(230, 90, 60));

	gl2d::Text cardTitle(font, "Drop shadow", 28.0f);
	cardTitle.setColor(gl2d::Color(35, 35, 40));
	cardTitle.setPosition(cardTopLeft + gl2d::Vec2(28.0f, 24.0f));

	gl2d::Text cardBody(font,
			"Rendered once into a transparent\noffscreen layer, then run through\n"
			"DropShadowEffect::run() -- the shadow\nfollows real per-pixel alpha, so the\n"
			"round badge casts a round shadow.",
			18.0f);
	cardBody.setColor(gl2d::Color(75, 75, 82));
	cardBody.setPosition(cardTopLeft + gl2d::Vec2(28.0f, 78.0f));

	gl2d::RectangleShape helpBackdrop(windowSize);
	helpBackdrop.setColor(gl2d::Color(30, 30, 30, 200));

	gl2d::Text helpText(font,
			"Controls\n"
			"\n"
			"Arrows   Shadow offset\n"
			"[ / ]    Blur radius\n"
			"1/2/3    Shadow color (black/navy/crimson)\n"
			"Space    Hold: compare (no shadow)\n"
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
					dropShadow.setShadowColor(gl2d::Color(0, 0, 0, 200));
				} else if (key->code == gl2d::Keyboard::Key::Num2) {
					dropShadow.setShadowColor(gl2d::Color(20, 30, 120, 200));
				} else if (key->code == gl2d::Keyboard::Key::Num3) {
					dropShadow.setShadowColor(gl2d::Color(150, 20, 30, 200));
				}
			} else if (const auto* resized = event->getIf<gl2d::Event::Resized>()) {
				/* The window's active view doesn't auto-follow a resize by design (see
				 * RenderWindow::setView), and contentLayer/shadowedLayer are fixed-size offscreen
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
					shadowedLayer = std::make_unique<gl2d::RenderTexture>(width, height);

					cardCenter = center + gl2d::Vec2(-150.0f, 0.0f);
					cardTopLeft = cardCenter - cardSize * 0.5f;
					card.setPosition(cardCenter);

					badgeCenter = center + gl2d::Vec2(300.0f, 0.0f);
					badge.setPosition(badgeCenter);

					cardTitle.setPosition(cardTopLeft + gl2d::Vec2(28.0f, 24.0f));
					cardBody.setPosition(cardTopLeft + gl2d::Vec2(28.0f, 78.0f));

					helpBackdrop.setSize(windowSize);
					status.setPosition(gl2d::Vec2(40.0f, windowSize.y - 40.0f));
				}
			}
		}

		float dt = clock.restart().asSeconds();
		compareBypass = gl2d::Keyboard::isKeyPressed(window, gl2d::Keyboard::Key::Space);

		gl2d::Vec2 offset = dropShadow.getOffset();
		const float offsetSpeed = 60.0f;
		if (gl2d::Keyboard::isKeyPressed(window, gl2d::Keyboard::Key::Left)) {
			offset.x -= offsetSpeed * dt;
		}
		if (gl2d::Keyboard::isKeyPressed(window, gl2d::Keyboard::Key::Right)) {
			offset.x += offsetSpeed * dt;
		}
		if (gl2d::Keyboard::isKeyPressed(window, gl2d::Keyboard::Key::Up)) {
			offset.y -= offsetSpeed * dt;
		}
		if (gl2d::Keyboard::isKeyPressed(window, gl2d::Keyboard::Key::Down)) {
			offset.y += offsetSpeed * dt;
		}
		dropShadow.setOffset(offset);

		float blurRadius = dropShadow.getBlurRadius();
		const float blurSpeed = 12.0f;
		if (gl2d::Keyboard::isKeyPressed(window, gl2d::Keyboard::Key::LBracket)) {
			blurRadius = std::max(0.0f, blurRadius - blurSpeed * dt);
		}
		if (gl2d::Keyboard::isKeyPressed(window, gl2d::Keyboard::Key::RBracket)) {
			blurRadius += blurSpeed * dt;
		}
		dropShadow.setBlurRadius(blurRadius);

		status.setString("offset (" + std::to_string(static_cast<int>(offset.x)) + ", "
				+ std::to_string(static_cast<int>(offset.y)) + ")   blur "
				+ std::to_string(static_cast<int>(blurRadius)) + "px"
				+ (compareBypass ? "   [comparing: shadow off]" : ""));

		/* The content layer -- everything that should cast a shadow -- is cleared fully transparent,
		 * never with an opaque page color: DropShadowEffect derives the whole shadow silhouette from
		 * this layer's alpha, so an opaque background here would make the "shadow" a solid rectangle
		 * covering the whole window instead of following the shapes. */
		window.clear(*contentLayer, gl2d::Color(0, 0, 0, 0));
		window.draw(card);
		window.draw(badge);
		window.draw(cardTitle);
		window.draw(cardBody);
		window.display(*contentLayer);

		if (!compareBypass) {
			dropShadow.run(window, contentLayer->getTexture(), *shadowedLayer);
		}

		const std::shared_ptr<gl2d::Texture2D>& resultTexture =
				compareBypass ? contentLayer->getTexture() : shadowedLayer->getTexture();

		window.clear(gl2d::Color(232, 232, 238));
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
