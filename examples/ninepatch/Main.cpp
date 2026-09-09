#include "gl2d/Gl2d.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

/*
 * Demonstrates NinePatchSprite against a plain Sprite stretched with Transformable::setScale, on a
 * single procedurally-built 64x64 panel texture (no asset file needed -- built with Texture2D::setData
 * at startup, the same approach the color grading LUT in examples/postprocess uses).
 *
 * The texture is a wood-brown frame around a parchment interior, with a small red dot punched near
 * each of its four corners. Those dots are the whole point of the demo: under a naive Sprite stretch
 * they smear into ellipses as soon as width and height scale unevenly, while NinePatchSprite keeps
 * each corner cell at its exact source texel size, so the dots stay perfect circles at every target
 * size -- including the live, continuously-resizing panel at the bottom.
 */

namespace {

constexpr uint32_t TEXTURE_SIZE = 64;
constexpr int32_t BORDER = 16;
constexpr uint32_t CORNER_DOT_RADIUS = 5;

/**
 * Builds the demo panel texture: a BORDER-texel wood-brown frame (with a slightly darker outer rim)
 * around a parchment-colored interior, with a red corner dot inset by BORDER/2 from each edge --
 * placed inside the corner cells that a nine-patch slice never stretches.
 */
std::shared_ptr<gl2d::Texture2D> buildPanelTexture() {
	constexpr uint8_t RIM[4] = {70, 45, 20, 255};
	constexpr uint8_t FRAME[4] = {150, 100, 50, 255};
	constexpr uint8_t INTERIOR[4] = {235, 225, 200, 255};
	constexpr uint8_t DOT[4] = {200, 40, 40, 255};

	std::vector<uint8_t> pixels(static_cast<std::size_t>(TEXTURE_SIZE) * TEXTURE_SIZE * 4);

	auto putPixel = [&](uint32_t x, uint32_t y, const uint8_t color[4]) {
		std::size_t offset = (static_cast<std::size_t>(y) * TEXTURE_SIZE + x) * 4;
		pixels[offset + 0] = color[0];
		pixels[offset + 1] = color[1];
		pixels[offset + 2] = color[2];
		pixels[offset + 3] = color[3];
	};

	for (uint32_t y = 0; y < TEXTURE_SIZE; ++y) {
		for (uint32_t x = 0; x < TEXTURE_SIZE; ++x) {
			int32_t edgeDistance = static_cast<int32_t>(std::min(
					std::min(x, TEXTURE_SIZE - 1 - x), std::min(y, TEXTURE_SIZE - 1 - y)));
			if (edgeDistance < 4) {
				putPixel(x, y, RIM);
			} else if (edgeDistance < BORDER) {
				putPixel(x, y, FRAME);
			} else {
				putPixel(x, y, INTERIOR);
			}
		}
	}

	const float dotCenters[4][2] = {
			{ BORDER / 2.0f, BORDER / 2.0f },
			{ TEXTURE_SIZE - BORDER / 2.0f, BORDER / 2.0f },
			{ BORDER / 2.0f, TEXTURE_SIZE - BORDER / 2.0f },
			{ TEXTURE_SIZE - BORDER / 2.0f, TEXTURE_SIZE - BORDER / 2.0f },
	};
	for (uint32_t y = 0; y < TEXTURE_SIZE; ++y) {
		for (uint32_t x = 0; x < TEXTURE_SIZE; ++x) {
			for (const auto& center : dotCenters) {
				float dx = static_cast<float>(x) + 0.5f - center[0];
				float dy = static_cast<float>(y) + 0.5f - center[1];
				if (dx * dx + dy * dy <= static_cast<float>(CORNER_DOT_RADIUS * CORNER_DOT_RADIUS)) {
					putPixel(x, y, DOT);
				}
			}
		}
	}

	auto texture = std::make_shared<gl2d::Texture2D>(TEXTURE_SIZE, TEXTURE_SIZE);
	texture->setData(pixels.data(), static_cast<uint32_t>(pixels.size()));
	return texture;
}

gl2d::Text makeLabel(const std::shared_ptr<gl2d::Font>& font, const std::string& string, const gl2d::Vec2& position) {
	gl2d::Text label(font, string, 18.0f);
	label.setPosition(position);
	label.setColor(gl2d::Color(220, 220, 225));
	return label;
}

} /* namespace */

int main() {
	gl2d::WindowProps windowProps("gl2d nine-patch", 1280, 720);
	gl2d::RenderWindow window(windowProps);

	auto panelTexture = buildPanelTexture();
	panelTexture->setSmooth(true);

	auto font = std::make_shared<gl2d::Font>("assets/Roboto-Regular.ttf");

	gl2d::Text title = makeLabel(font, "NinePatchSprite vs. Sprite -- same 64x64 texture, same target sizes",
			gl2d::Vec2(40.0f, 20.0f));
	title.setCharacterSize(22.0f);

	gl2d::Text sourceLabel = makeLabel(font, "source texture (64x64, border = 16)", gl2d::Vec2(940.0f, 60.0f));

	gl2d::Sprite sourcePreview(panelTexture);
	sourcePreview.setPosition(gl2d::Vec2(960.0f, 90.0f));

	gl2d::Text spriteRowLabel = makeLabel(font,
			"Sprite + setScale() -- frame and corner dots stretch into the fill", gl2d::Vec2(40.0f, 70.0f));

	gl2d::Text ninePatchRowLabel = makeLabel(font,
			"NinePatchSprite + setBorder(16) -- corners stay exact texels, only the middle stretches",
			gl2d::Vec2(40.0f, 260.0f));

	gl2d::Text liveLabel = makeLabel(font, "Live resize -- corners stay circular at every size", gl2d::Vec2(40.0f, 440.0f));

	/* Same target widths for both rows, so the two are directly comparable at each column; the first
	 * (24) is narrower than the 32-texel border sum, exercising NinePatchSprite::setBorder's
	 * proportional-shrink clamp instead of letting the corners overlap. */
	constexpr float ROW_HEIGHT = 100.0f;
	constexpr float TARGET_WIDTHS[] = { 24.0f, 60.0f, 160.0f, 320.0f };
	constexpr float GAP = 24.0f;

	std::vector<gl2d::Sprite> stretchedSprites;
	std::vector<gl2d::NinePatchSprite> ninePatchSprites;
	stretchedSprites.reserve(4);
	ninePatchSprites.reserve(4);

	float cursorX = 40.0f;
	for (float width : TARGET_WIDTHS) {
		gl2d::Sprite& sprite = stretchedSprites.emplace_back(panelTexture);
		sprite.setPosition(gl2d::Vec2(cursorX, 100.0f));
		sprite.setScale(gl2d::Vec2(width / static_cast<float>(TEXTURE_SIZE), ROW_HEIGHT / static_cast<float>(TEXTURE_SIZE)));

		gl2d::NinePatchSprite& ninePatch = ninePatchSprites.emplace_back(panelTexture);
		ninePatch.setBorder(BORDER);
		ninePatch.setSize(gl2d::Vec2(width, ROW_HEIGHT));
		ninePatch.setPosition(gl2d::Vec2(cursorX, 290.0f));

		cursorX += width + GAP;
	}

	gl2d::NinePatchSprite livePanel(panelTexture);
	livePanel.setBorder(BORDER);
	livePanel.setPosition(gl2d::Vec2(40.0f, 470.0f));

	gl2d::Text liveSizeText = makeLabel(font, "", gl2d::Vec2(420.0f, 440.0f));

	gl2d::Clock clock;
	while (!window.shouldClose()) {
		while (std::optional<gl2d::Event> event = window.pollEvent()) {
			if (event->is<gl2d::Event::Closed>()) {
				window.close();
			} else if (const auto* key = event->getIf<gl2d::Event::KeyPressed>()) {
				if (key->code == gl2d::Keyboard::Key::Escape) {
					window.close();
				}
			}
		}

		float time = clock.getElapsedTime().asSeconds();
		float width = 260.0f + 220.0f * (0.5f + 0.5f * std::sin(time * 0.6f));
		float height = 130.0f + 90.0f * (0.5f + 0.5f * std::sin(time * 0.9f + 1.5f));
		livePanel.setSize(gl2d::Vec2(width, height));
		liveSizeText.setString("size: " + std::to_string(static_cast<int>(width)) + " x "
				+ std::to_string(static_cast<int>(height)));

		window.clear(gl2d::Color(28, 28, 34));

		window.draw(title);
		window.draw(sourceLabel);
		window.draw(sourcePreview);
		window.draw(spriteRowLabel);
		window.draw(ninePatchRowLabel);
		window.draw(liveLabel);

		for (gl2d::Sprite& sprite : stretchedSprites) {
			window.draw(sprite);
		}
		for (gl2d::NinePatchSprite& ninePatch : ninePatchSprites) {
			window.draw(ninePatch);
		}
		window.draw(livePanel);
		window.draw(liveSizeText);

		window.display();
	}

	return 0;
}
