#include "gl2d/Gl2d.hpp"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

/*
 * Demonstrates SpriteSheet (a texture cut into a uniform grid of frames, plus named regions for
 * parts of a sheet that aren't uniformly gridded) and AnimatedSprite (a Sprite that flips through a
 * sheet's frames -- grid or named -- over time), loading assets/spritesheet.png: a character drawn
 * 80x94 texels per frame, laid out as an 8-column x 5-row grid (640x470 total) -- one animation per
 * row.
 *
 * Rows 0, 1, 2 and 4 are clean uniform grids (confirmed by measuring each row's actual sprite
 * bounding boxes: every frame sits fully inside its own 80x94 grid cell), so they're played with
 * AnimatedSprite::setFrames over SpriteSheet grid indices, same as any regular spritesheet.
 *
 * Row 3 (run into a fall-to-the-ground sequence) is not: it holds only 7 real frames, not 8 -- and
 * measuring their tight pixel bounds shows the last 4 shrink from 85 down to 36 texels tall (the
 * character toppling and landing), with frame 5 straddling two nominal grid columns outright. A
 * fixed-size grid cell can't address that, so each of the 7 frames is registered as a named
 * SpriteSheet region instead (see buildFallSequenceRegions), with its bottom edge padded down to the
 * row's shared ground line (y = 376, the nominal row bottom) so every frame's rectangle -- despite
 * their very different heights -- represents the same "feet on the ground" reference. Combined with
 * groundedOrigin (a bottom-center pivot recomputed from whichever rectangle is currently showing),
 * the character's feet stay planted instead of jittering vertically as the frame height changes;
 * applied to every row here for a consistent pivot, though only row 3 actually needs the per-frame
 * recomputation since the others' grid cells never change size.
 */

namespace {

constexpr const char* SPRITESHEET_PATH = "assets/spritesheet.png";

constexpr uint32_t FRAME_WIDTH = 80;
constexpr uint32_t FRAME_HEIGHT = 94;
constexpr std::size_t ROW_COUNT = 5;
constexpr std::size_t FALL_ROW = 3;

/* How many of the 8 grid columns each of the *other* rows actually uses -- row 3 is handled
 * separately (see buildFallSequenceRegions) since it isn't a uniform grid at all. */
constexpr std::array<std::size_t, ROW_COUNT> ROW_FRAME_COUNTS = {8, 6, 6, 0, 2};

constexpr float SPRITE_SCALE = 2.2f;
constexpr float FRAME_TIME_SECONDS = 1.0f / 10.0f;

/**
 * Builds the grid frame subsequence for one of the uniform rows: grid indices `row * columns` to
 * `row * columns + ROW_FRAME_COUNTS[row] - 1`, in order.
 */
std::vector<std::size_t> rowFrames(const gl2d::SpriteSheet& sheet, std::size_t row) {
	std::vector<std::size_t> frames(ROW_FRAME_COUNTS[row]);
	for (std::size_t i = 0; i < frames.size(); ++i) {
		frames[i] = row * sheet.getColumnCount() + i;
	}
	return frames;
}

/**
 * Registers row 3's 7 real frames as named regions on the sheet (measured directly from the PNG's
 * pixel content -- see the file comment above) and returns their names in playback order, ready for
 * AnimatedSprite::setRegionFrames. Each rectangle uses the frame's tight horizontal bounds and top,
 * but its bottom is padded down to y = 376 -- the row's nominal bottom edge, shared by every frame --
 * so every one of the 7 rectangles anchors to the same ground line despite their very different
 * heights (78 down to 36 texels).
 */
std::vector<std::string> buildFallSequenceRegions(gl2d::SpriteSheet& sheet) {
	struct FallFrame {
		const char* name;
		gl2d::IntRect rect;
	};

	constexpr std::array<FallFrame, 7> FRAMES = {{
			{"fall0", gl2d::IntRect(11, 298, 64, 78)},
			{"fall1", gl2d::IntRect(93, 298, 65, 78)},
			{"fall2", gl2d::IntRect(173, 297, 66, 79)},
			{"fall3", gl2d::IntRect(277, 291, 45, 85)},
			{"fall4", gl2d::IntRect(343, 291, 51, 85)},
			{"fall5", gl2d::IntRect(413, 315, 80, 61)},
			{"fall6", gl2d::IntRect(504, 340, 81, 36)},
	}};

	std::vector<std::string> names;
	names.reserve(FRAMES.size());
	for (const FallFrame& frame : FRAMES) {
		sheet.setRegion(frame.name, frame.rect);
		names.emplace_back(frame.name);
	}
	return names;
}

/**
 * Recomputes this sprite's origin from whichever texture rectangle it's currently showing, pivoting
 * on the bottom-center of the frame. Frames of equal size (rows 0, 1, 2, 4) get the same origin every
 * time, so this is a no-op in practice for them; row 3's animation is exactly why it exists.
 */
void applyGroundedOrigin(gl2d::AnimatedSprite& sprite) {
	gl2d::IntRect rect = sprite.getTextureRect();
	sprite.setOrigin(gl2d::Vec2(static_cast<float>(std::abs(rect.width)) * 0.5f, static_cast<float>(std::abs(rect.height))));
}

} /* namespace */

int main() {
	gl2d::WindowProps windowProps("gl2d spritesheet", 1280, 720);
	gl2d::RenderWindow window(windowProps);

	gl2d::Vec2 windowSize(static_cast<float>(window.getWidth()), static_cast<float>(window.getHeight()));

	auto texture = std::make_shared<gl2d::Texture2D>(SPRITESHEET_PATH);
	texture->setSmooth(false);

	auto sheet = std::make_shared<gl2d::SpriteSheet>(texture, FRAME_WIDTH, FRAME_HEIGHT);

	std::vector<gl2d::AnimatedSprite> animations;
	animations.reserve(ROW_COUNT);
	for (std::size_t row = 0; row < ROW_COUNT; ++row) {
		gl2d::AnimatedSprite& sprite = animations.emplace_back(sheet);
		if (row == FALL_ROW) {
			sprite.setRegionFrames(buildFallSequenceRegions(*sheet));
		} else {
			sprite.setFrames(rowFrames(*sheet, row));
		}
		sprite.setFrameTime(gl2d::Time::seconds(FRAME_TIME_SECONDS));
		sprite.setScale(gl2d::Vec2(SPRITE_SCALE, SPRITE_SCALE));
		sprite.setPosition(gl2d::Vec2(
				windowSize.x * static_cast<float>(row + 1) / static_cast<float>(ROW_COUNT + 1), windowSize.y * 0.75f));
		applyGroundedOrigin(sprite);
	}

	gl2d::Clock frameClock;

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

		gl2d::Time deltaTime = frameClock.restart();

		window.clear(gl2d::Color(18, 18, 24));
		for (gl2d::AnimatedSprite& sprite : animations) {
			sprite.update(deltaTime);
			applyGroundedOrigin(sprite);
			window.draw(sprite);
		}
		window.display();
	}

	return 0;
}
