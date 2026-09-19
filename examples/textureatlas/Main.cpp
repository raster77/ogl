#include "gl2d/Gl2d.hpp"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

/*
 * Demonstrates TextureAtlas: separately-sourced images -- eighteen terrain tiles and thirteen
 * scenery props, all cropped out of assets/texture-atlas.png (an 800x367 platformer sheet), plus one
 * coin icon built at runtime with ImageData -- packed into a single runtime-built texture, then used
 * to lay out a small platformer level from a character map, the way a game would. The whole level
 * draws from that one texture (one RenderWindow::MAX_TEXTURE_SLOTS slot) instead of dozens. Crop
 * rectangles were measured directly from the PNG's pixel content.
 *
 * Where examples/spritesheet demonstrates SpriteSheet -- cutting a single, already-authored image
 * into a grid and named regions -- this one demonstrates the complementary case: building that
 * single image yourself, out of pieces that started out in different places (here, crops of one
 * file and one procedural buffer; in a real project, just as easily several small sprite files that
 * were never meant to share a texture at all).
 */

namespace {

constexpr const char* ATLAS_SOURCE = "assets/texture-atlas.png";

constexpr uint32_t MAP_COLUMNS = 16;
constexpr uint32_t MAP_ROWS = 9;
constexpr float TILE_DRAW_SIZE = 64.0f;

constexpr uint32_t WINDOW_WIDTH = MAP_COLUMNS * static_cast<uint32_t>(TILE_DRAW_SIZE);
constexpr uint32_t WINDOW_HEIGHT = MAP_ROWS * static_cast<uint32_t>(TILE_DRAW_SIZE);

/* The sheet's terrain tiles are 78 texels square, drawn with a 1-texel anti-aliased rim and spaced
 * 6-8 transparent texels apart, irregularly -- hence a table of measured left/top edges rather than
 * an origin and a pitch. Cropping a whole grid cell would carry that transparent spacing along, and
 * the level would show the sky between every pair of tiles. */
constexpr int32_t SHEET_TILE_LEFT[] = {13, 97, 183, 267, 352};
constexpr int32_t SHEET_TILE_TOP[] = {17, 102, 187, 271};

/* What is packed: each tile's interior, two texels in -- past its anti-aliased rim and the one-texel
 * darker outline drawn just inside it -- so that two tiles laid side by side meet on their plain
 * content, rather than on an outline that would draw the grid over the level. */
constexpr int32_t TILE_CROP_INSET = 2;
constexpr int32_t TILE_CROP_SIZE = 74;

gl2d::IntRect sheetTile(int32_t column, int32_t row) {
	return gl2d::IntRect(SHEET_TILE_LEFT[column] + TILE_CROP_INSET, SHEET_TILE_TOP[row] + TILE_CROP_INSET,
			TILE_CROP_SIZE, TILE_CROP_SIZE);
}

/**
 * One terrain tile: the character standing for it in LEVEL below, and its cell on the sheet.
 */
struct TileKind {
	char code;
	const char* name;
	int32_t sheetColumn;
	int32_t sheetRow;
};

constexpr TileKind TILE_KINDS[] = {
		{'A', "topLeft", 1, 0}, {'T', "top", 2, 0}, {'B', "topRight", 3, 0},
		{'L', "wallLeft", 1, 1}, {'F', "fill", 2, 1}, {'R', "wallRight", 3, 1},
		{'g', "ledgeLeft", 0, 2}, {'i', "innerLeft", 1, 2}, {'b', "bottom", 2, 2},
		{'j', "innerRight", 3, 2}, {'h', "ledgeRight", 4, 2},
		{'l', "bottomLeft", 0, 3}, {'r', "bottomRight", 4, 3},
		{'p', "platformLeft", 1, 3}, {'m', "platformMid", 2, 3}, {'q', "platformRight", 3, 3},
		{'W', "waterTop", 4, 0}, {'w', "water", 4, 1},
};

const TileKind* findTileKind(char code) {
	for (const TileKind& kind : TILE_KINDS) {
		if (kind.code == code) {
			return &kind;
		}
	}
	return nullptr;
}

/* The level, one character per 64x64 cell ('.' is sky); see TILE_KINDS for the legend. A raised
 * ledge on the left, a pond with a floating platform above it, a raised plateau on the right and a
 * small floating island in the sky. */
constexpr const char* LEVEL[MAP_ROWS] = {
		"................",
		"...ATB..........",
		"...lbr..........",
		".......pmq......",
		"..ATB.......ATTT",
		"..LFR.......LFFF",
		"TgiFjhBWWWATiFFF",
		"FFFFFFRwwwLFFFFF",
		"FFFFFFRwwwLFFFFF",
};

/**
 * One prop's crop rectangle (measured on the sheet), its scale, and where it stands: its left edge
 * in (possibly fractional) tile columns, and the map row whose top surface it stands on.
 */
struct PropPlacement {
	const char* name;
	gl2d::IntRect sourceRect;
	float scale;
	float column;
	uint32_t surfaceRow;
};

/* How far a prop sinks into the tile it stands on, so it stands in the grass rather than on its tips. */
constexpr float GRASS_DEPTH = 8.0f;

const std::vector<PropPlacement>& propPlacements() {
	static const std::vector<PropPlacement> PLACEMENTS = {
			{"treeA", gl2d::IntRect(446, 91, 170, 182), 0.5f, 0.1f, 6},
			{"bushSmall1", gl2d::IntRect(670, 306, 44, 28), 1.0f, 1.2f, 6},
			{"crate", gl2d::IntRect(453, 32, 47, 47), 1.0f, 2.3f, 4},
			{"mushroomPink", gl2d::IntRect(615, 52, 31, 25), 1.2f, 3.3f, 4},
			{"sign", gl2d::IntRect(513, 38, 38, 40), 1.0f, 4.1f, 4},
			{"bushBig1", gl2d::IntRect(479, 301, 81, 39), 1.0f, 5.0f, 6},
			{"rocks", gl2d::IntRect(704, 18, 54, 32), 1.0f, 7.4f, 3},
			{"mushroomOrange", gl2d::IntRect(648, 52, 31, 25), 1.2f, 8.6f, 3},
			{"arrow", gl2d::IntRect(567, 39, 37, 39), 1.0f, 10.3f, 6},
			{"bushSmall2", gl2d::IntRect(725, 306, 44, 28), 1.0f, 11.1f, 6},
			{"treeB", gl2d::IntRect(619, 107, 170, 166), 0.5f, 12.8f, 4},
			{"bushBig2", gl2d::IntRect(567, 300, 80, 41), 1.0f, 12.1f, 4},
			{"stump", gl2d::IntRect(697, 67, 69, 26), 1.0f, 14.3f, 4},
	};
	return PLACEMENTS;
}

/**
 * Builds a small round coin icon directly in an ImageData buffer -- the "not every image comes from
 * a file" half of TextureAtlas's addImage overloads.
 */
gl2d::ImageData buildCoinImage(uint32_t diameter) {
	gl2d::ImageData image(static_cast<int>(diameter), static_cast<int>(diameter));
	float radius = static_cast<float>(diameter) / 2.0f;

	for (uint32_t y = 0; y < diameter; ++y) {
		for (uint32_t x = 0; x < diameter; ++x) {
			float dx = static_cast<float>(x) + 0.5f - radius;
			float dy = static_cast<float>(y) + 0.5f - radius;
			float distance = std::sqrt(dx * dx + dy * dy);
			std::size_t offset = (static_cast<std::size_t>(y) * diameter + x) * 4;

			if (distance > radius) {
				continue; /* Left at (0, 0, 0, 0) by ImageData's constructor. */
			}

			bool rim = distance > radius - 2.0f;
			image.data[offset + 0] = rim ? 190 : 255;
			image.data[offset + 1] = rim ? 150 : 210;
			image.data[offset + 2] = rim ? 30 : 60;
			image.data[offset + 3] = 255;
		}
	}

	return image;
}

gl2d::Text makeLabel(const std::shared_ptr<gl2d::Font>& font, const std::string& string, const gl2d::Vec2& position) {
	gl2d::Text label(font, string, 18.0f);
	label.setPosition(position);
	label.setColor(gl2d::Color(30, 40, 60));
	return label;
}

} /* namespace */

int main() {
	gl2d::WindowProps windowProps("gl2d texture atlas", WINDOW_WIDTH, WINDOW_HEIGHT);
	gl2d::RenderWindow window(windowProps);

	/* One shared atlas for everything below: 18 tile crops, 13 prop crops (all out of the same
	 * ATLAS_SOURCE file) and 1 procedural coin -- 32 images, 1 texture. Extruded by one texel: under
	 * GL_LINEAR, a fragment on a sprite's edge samples half a texel past the rectangle it was given,
	 * and without extrusion that half texel would be the atlas's transparent gap, outlining every
	 * tile of the level with a faint seam. */
	gl2d::TextureAtlas atlas(1024, 1, 1);

	for (const TileKind& kind : TILE_KINDS) {
		atlas.addImage(kind.name, ATLAS_SOURCE, sheetTile(kind.sheetColumn, kind.sheetRow));
	}
	for (const PropPlacement& prop : propPlacements()) {
		atlas.addImage(prop.name, ATLAS_SOURCE, prop.sourceRect);
	}
	atlas.addImage("coin", buildCoinImage(28));

	const std::shared_ptr<gl2d::Texture2D>& atlasTexture = atlas.getTexture();

	auto makeSprite = [&](const char* name) {
		gl2d::Sprite sprite(atlasTexture);
		if (const gl2d::IntRect* region = atlas.getRegion(name)) {
			sprite.setTextureRect(*region);
		}
		return sprite;
	};

	/* --- Terrain: one sprite per non-sky cell of LEVEL. --- */
	const float tileScale = TILE_DRAW_SIZE / static_cast<float>(TILE_CROP_SIZE);

	std::vector<gl2d::Sprite> tileSprites;
	for (uint32_t row = 0; row < MAP_ROWS; ++row) {
		for (uint32_t column = 0; column < MAP_COLUMNS; ++column) {
			const TileKind* kind = findTileKind(LEVEL[row][column]);
			if (!kind) {
				continue;
			}
			gl2d::Sprite& tile = tileSprites.emplace_back(makeSprite(kind->name));
			tile.setScale(gl2d::Vec2(tileScale, tileScale));
			tile.setPosition(gl2d::Vec2(static_cast<float>(column) * TILE_DRAW_SIZE,
					static_cast<float>(row) * TILE_DRAW_SIZE));
		}
	}

	/* --- Scenery: each prop's own crop, scaled individually (a 170x182 tree next to a 38x40 sign
	 * would otherwise dwarf it) and stood on the top of the tile below it. --- */
	std::vector<gl2d::Sprite> propSprites;
	for (const PropPlacement& prop : propPlacements()) {
		gl2d::Sprite& sprite = propSprites.emplace_back(makeSprite(prop.name));
		sprite.setScale(gl2d::Vec2(prop.scale, prop.scale));
		float height = static_cast<float>(prop.sourceRect.height) * prop.scale;
		float surfaceY = static_cast<float>(prop.surfaceRow) * TILE_DRAW_SIZE + GRASS_DEPTH;
		sprite.setPosition(gl2d::Vec2(prop.column * TILE_DRAW_SIZE, surfaceY - height));
	}

	/* --- Coins bobbing over the pond, under the floating platform. --- */
	constexpr uint32_t POND_START_COLUMN = 7;
	constexpr uint32_t POND_COLUMNS = 3;
	constexpr float COIN_BASE_Y = 5.0f * TILE_DRAW_SIZE;

	std::vector<gl2d::Sprite> coinSprites;
	std::vector<float> coinBasePositionsX;
	for (uint32_t i = 0; i < POND_COLUMNS; ++i) {
		gl2d::Sprite& coin = coinSprites.emplace_back(makeSprite("coin"));
		float x = (static_cast<float>(POND_START_COLUMN + i) + 0.5f) * TILE_DRAW_SIZE - 14.0f;
		coinBasePositionsX.push_back(x);
		coin.setPosition(gl2d::Vec2(x, COIN_BASE_Y));
	}

	auto font = std::make_shared<gl2d::Font>("assets/Roboto-Regular.ttf");
	gl2d::Text title = makeLabel(font,
			"TextureAtlas: 32 images (18 tile crops + 13 prop crops + 1 procedural coin) packed into "
			"one runtime texture", gl2d::Vec2(20.0f, 16.0f));
	gl2d::Text subtitle = makeLabel(font,
			"the level is laid out from a character map; every tile, prop and coin shares that one "
			"atlas texture", gl2d::Vec2(20.0f, 40.0f));
	subtitle.setColor(gl2d::Color(40, 90, 50));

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
		for (std::size_t i = 0; i < coinSprites.size(); ++i) {
			float bob = 6.0f * std::sin(time * 2.5f + static_cast<float>(i) * 1.7f);
			coinSprites[i].setPosition(gl2d::Vec2(coinBasePositionsX[i], COIN_BASE_Y + bob));
		}

		window.clear(gl2d::Color(150, 200, 235));

		for (gl2d::Sprite& tile : tileSprites) {
			window.draw(tile);
		}
		for (gl2d::Sprite& prop : propSprites) {
			window.draw(prop);
		}
		for (gl2d::Sprite& coin : coinSprites) {
			window.draw(coin);
		}

		window.draw(title);
		window.draw(subtitle);

		window.display();
	}

	return 0;
}
