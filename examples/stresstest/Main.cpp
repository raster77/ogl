#include "gl2d/Gl2d.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <optional>
#include <random>
#include <string>
#include <vector>

namespace {

/* Deliberately low: a shape count well within reach here already needs more than one flush per
 * frame, exercising RenderWindow::flushQuadBatch the way a heavier game would -- exactly the path
 * VertexBuffer::setData's buffer orphaning targets. */
constexpr uint32_t QUADS_PER_BATCH = 2000;

/* RenderWindow::MAX_TEXTURE_SLOTS is 8, slot 0 reserved for the shared white texture, leaving 7 for
 * user textures (see CLAUDE.md). "Multi texture" mode below deliberately cycles through all 7, so a
 * batch can hold at most 7 quads with distinct textures before it must flush to free a slot --
 * forcing far more flushes per frame than "single texture" mode, which only splits at
 * QUADS_PER_BATCH. */
constexpr uint32_t MULTI_TEXTURE_COUNT = 7;

constexpr std::size_t INITIAL_QUAD_COUNT = 8000;
constexpr std::size_t QUAD_COUNT_STEP = 2000;
constexpr std::size_t MAX_QUAD_COUNT = 200000;

constexpr float QUAD_SIZE = 6.0f;
constexpr float MIN_SPEED = 60.0f;
constexpr float MAX_SPEED = 220.0f;

static const char* FLUCTUATION_FONT_PATH = "assets/Fluctuation.otf";

const gl2d::Color MULTI_TEXTURE_PALETTE[MULTI_TEXTURE_COUNT] = {
	gl2d::Color(230, 51, 76), gl2d::Color(230, 153, 51), gl2d::Color(214, 230, 51),
	gl2d::Color(76, 230, 102), gl2d::Color(51, 200, 230), gl2d::Color(102, 76, 230),
	gl2d::Color(230, 51, 199),
};

struct Quad {
	gl2d::Vec2 position;
	gl2d::Vec2 velocity;
	gl2d::Color tint;
	uint32_t textureIndex;
};

/**
 * Builds one 1x1 texture per palette color, for "multi texture" mode: cycling through them forces a
 * texture-slot change on (almost) every quad, unlike "single texture" mode's one shared texture.
 */
std::vector<std::shared_ptr<gl2d::Texture2D>> makePaletteTextures() {
	std::vector<std::shared_ptr<gl2d::Texture2D>> textures;
	textures.reserve(MULTI_TEXTURE_COUNT);

	for (const gl2d::Color& color : MULTI_TEXTURE_PALETTE) {
		auto texture = std::make_shared<gl2d::Texture2D>(1, 1);
		uint8_t pixel[4] = { color.r, color.g, color.b, color.a };
		texture->setData(pixel, sizeof(pixel));
		textures.push_back(texture);
	}

	return textures;
}

Quad makeRandomQuad(std::mt19937& random, int windowWidth, int windowHeight, uint32_t textureIndex) {
	std::uniform_real_distribution<float> xRange(0.0f, static_cast<float>(windowWidth) - QUAD_SIZE);
	std::uniform_real_distribution<float> yRange(0.0f, static_cast<float>(windowHeight) - QUAD_SIZE);
	std::uniform_real_distribution<float> angleRange(0.0f, 2.0f * 3.14159265f);
	std::uniform_real_distribution<float> speedRange(MIN_SPEED, MAX_SPEED);
	std::uniform_int_distribution<int> colorChannelRange(80, 255);

	float angle = angleRange(random);
	float speed = speedRange(random);

	Quad quad;
	quad.position = gl2d::Vec2(xRange(random), yRange(random));
	quad.velocity = gl2d::Vec2(std::cos(angle), std::sin(angle)) * speed;
	quad.tint = gl2d::Color(
			static_cast<uint8_t>(colorChannelRange(random)),
			static_cast<uint8_t>(colorChannelRange(random)),
			static_cast<uint8_t>(colorChannelRange(random)));
	quad.textureIndex = textureIndex;
	return quad;
}

void updateQuad(Quad& quad, float dt, int windowWidth, int windowHeight) {
	quad.position = quad.position + quad.velocity * dt;

	if (quad.position.x < 0.0f) {
		quad.position.x = 0.0f;
		quad.velocity.x = -quad.velocity.x;
	} else if (quad.position.x > static_cast<float>(windowWidth) - QUAD_SIZE) {
		quad.position.x = static_cast<float>(windowWidth) - QUAD_SIZE;
		quad.velocity.x = -quad.velocity.x;
	}

	if (quad.position.y < 0.0f) {
		quad.position.y = 0.0f;
		quad.velocity.y = -quad.velocity.y;
	} else if (quad.position.y > static_cast<float>(windowHeight) - QUAD_SIZE) {
		quad.position.y = static_cast<float>(windowHeight) - QUAD_SIZE;
		quad.velocity.y = -quad.velocity.y;
	}
}

} /* namespace */

int main() {
	gl2d::WindowProps windowProps("gl2d stress test", 1280, 720, QUADS_PER_BATCH);
	gl2d::RenderWindow window(windowProps);
	window.setVSync(false);

	int windowWidth = window.getWidth();
	int windowHeight = window.getHeight();

	std::mt19937 random(std::random_device{}());

	std::vector<std::shared_ptr<gl2d::Texture2D>> paletteTextures = makePaletteTextures();

	auto sharedTexture = std::make_shared<gl2d::Texture2D>(1, 1);
	uint8_t whitePixel[4] = { 255, 255, 255, 255 };
	sharedTexture->setData(whitePixel, sizeof(whitePixel));

	std::vector<Quad> quads;
	quads.reserve(MAX_QUAD_COUNT);
	for (std::size_t i = 0; i < INITIAL_QUAD_COUNT; ++i) {
		quads.push_back(makeRandomQuad(random, windowWidth, windowHeight,
				static_cast<uint32_t>(i) % MULTI_TEXTURE_COUNT));
	}

	bool multiTexture = false;

	auto fluctuationFont = std::make_shared<gl2d::Font>(FLUCTUATION_FONT_PATH);
	gl2d::Text titleText(fluctuationFont, "gl2d stress test", 36.0f);
	titleText.setColor(gl2d::Color(230, 230, 230));
	titleText.setPosition(gl2d::Vec2(30.0f, 20.0f));

	gl2d::Text infoText(fluctuationFont, "", 20.0f);
	infoText.setColor(gl2d::Color(200, 200, 200));
	infoText.setPosition(gl2d::Vec2(30.0f, 70.0f));

	/* Dark gray, 75% alpha panel behind the title/info text so it stays legible over the moving
	 * quads. */
	gl2d::RectangleShape textBackground;
	textBackground.setPosition(gl2d::Vec2(15.0f, 10.0f));
	textBackground.setSize(gl2d::Vec2(650.0f, 190.0f));
	textBackground.setColor(gl2d::Color(30, 30, 30, 191));

	gl2d::Sprite sprite;
	sprite.setScale(gl2d::Vec2(QUAD_SIZE, QUAD_SIZE));

	gl2d::Clock frameClock;
	float fpsAccumulator = 0.0f;
	int fpsFrameCount = 0;
	int fps = 0;

	while (!window.shouldClose()) {
		while (std::optional<gl2d::Event> event = window.pollEvent()) {
			if (event->is<gl2d::Event::Closed>()) {
				window.close();
			} else if (const auto* key = event->getIf<gl2d::Event::KeyPressed>()) {
				if (key->code == gl2d::Keyboard::Key::Escape) {
					window.close();
				} else if (key->code == gl2d::Keyboard::Key::Up) {
					std::size_t newCount = std::min(quads.size() + QUAD_COUNT_STEP, MAX_QUAD_COUNT);
					while (quads.size() < newCount) {
						quads.push_back(makeRandomQuad(random, windowWidth, windowHeight,
								static_cast<uint32_t>(quads.size()) % MULTI_TEXTURE_COUNT));
					}
				} else if (key->code == gl2d::Keyboard::Key::Down) {
					std::size_t newCount = quads.size() >= QUAD_COUNT_STEP ? quads.size() - QUAD_COUNT_STEP : 0;
					quads.resize(newCount);
				} else if (key->code == gl2d::Keyboard::Key::T) {
					multiTexture = !multiTexture;
				}
			}
		}

		float dt = frameClock.restart().asSeconds();

		/* Averaged over a short window rather than shown per-frame, since an instantaneous 1/dt
		 * jitters even when the frame rate itself is stable. */
		fpsAccumulator += dt;
		fpsFrameCount++;
		if (fpsAccumulator >= 0.5f) {
			fps = static_cast<int>(std::round(static_cast<float>(fpsFrameCount) / fpsAccumulator));
			fpsAccumulator = 0.0f;
			fpsFrameCount = 0;
		}

		for (Quad& quad : quads) {
			updateQuad(quad, dt, windowWidth, windowHeight);
		}

		infoText.setString(
				"Quads: " + std::to_string(quads.size()) + "  (Up/Down: +/-" + std::to_string(QUAD_COUNT_STEP)
						+ ")\n"
				"Texture mode: "
						+ (multiTexture ? "multi (7 textures, forces frequent flushes)" : "single (batches freely)")
						+ "  (T to toggle)\n"
				"Batch size: " + std::to_string(QUADS_PER_BATCH) + " quads/flush\n"
				"FPS: " + std::to_string(fps));

		window.clear(gl2d::Color(18, 18, 24));

		if (multiTexture) {
			sprite.setColor(gl2d::Color::WHITE);
			for (const Quad& quad : quads) {
				sprite.setTexture(paletteTextures[quad.textureIndex]);
				sprite.setPosition(quad.position);
				window.draw(sprite);
			}
		} else {
			sprite.setTexture(sharedTexture);
			for (const Quad& quad : quads) {
				sprite.setColor(quad.tint);
				sprite.setPosition(quad.position);
				window.draw(sprite);
			}
		}

		window.draw(textBackground);
		window.draw(titleText);
		window.draw(infoText);

		window.display();
	}

	return 0;
}
