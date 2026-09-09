#include "gl2d/Font.hpp"

#include <stb_truetype.h>

#include <algorithm>
#include <fstream>
#include <iostream>

namespace gl2d {

Font::Font(const std::string& path) : lineHeight(0.0f), ascent(0.0f), descent(0.0f) {
	std::ifstream file(path, std::ios::binary | std::ios::ate);
	if (!file) {
		std::cerr << "[gl2d] failed to open font: " << path << std::endl;
		return;
	}

	std::streamsize fileSize = file.tellg();
	file.seekg(0, std::ios::beg);

	if (fileSize <= 0) {
		std::cerr << "[gl2d] empty or unreadable font: " << path << std::endl;
		return;
	}

	std::vector<unsigned char> fontData(static_cast<size_t>(fileSize));
	if (!file.read(reinterpret_cast<char*>(fontData.data()), fileSize)) {
		std::cerr << "[gl2d] failed to read font: " << path << std::endl;
		return;
	}

	std::vector<unsigned char> atlasBitmap(ATLAS_SIZE * ATLAS_SIZE);
	std::vector<stbtt_bakedchar> bakedChars(CODEPOINT_COUNT);

	int bakeResult = stbtt_BakeFontBitmap(fontData.data(), 0, BAKED_PIXEL_HEIGHT, atlasBitmap.data(),
			static_cast<int>(ATLAS_SIZE), static_cast<int>(ATLAS_SIZE), static_cast<int>(FIRST_CODEPOINT),
			static_cast<int>(CODEPOINT_COUNT), bakedChars.data());
	if (bakeResult <= 0) {
		std::cerr << "[gl2d] failed to bake font atlas (glyphs did not fit): " << path << std::endl;
		return;
	}

	float lineGap = 0.0f;
	stbtt_GetScaledFontVMetrics(fontData.data(), 0, BAKED_PIXEL_HEIGHT, &ascent, &descent, &lineGap);
	lineHeight = ascent - descent + lineGap;

	glyphs.resize(CODEPOINT_COUNT);
	for (uint32_t i = 0; i < CODEPOINT_COUNT; ++i) {
		const stbtt_bakedchar& baked = bakedChars[i];

		glyphs[i].texCoordMin = Vec2(static_cast<float>(baked.x0) / static_cast<float>(ATLAS_SIZE),
				static_cast<float>(baked.y0) / static_cast<float>(ATLAS_SIZE));
		glyphs[i].texCoordMax = Vec2(static_cast<float>(baked.x1) / static_cast<float>(ATLAS_SIZE),
				static_cast<float>(baked.y1) / static_cast<float>(ATLAS_SIZE));
		glyphs[i].size = Vec2(static_cast<float>(baked.x1 - baked.x0), static_cast<float>(baked.y1 - baked.y0));
		glyphs[i].bearing = Vec2(baked.xoff, baked.yoff);
		glyphs[i].advance = baked.xadvance;
	}

	/* EXTRA_CODEPOINTS sit far outside Latin-1 and far apart from each other, so they can't be
	 * folded into the stbtt_BakeFontBitmap range above without baking (and wasting atlas space on)
	 * every unwanted codepoint in between. Instead they're packed individually, one
	 * stbtt_GetCodepointBitmap call per symbol, into the rows the bake above left unused --
	 * bakeResult, already checked positive, is exactly that row (see stbtt_BakeFontBitmap's return
	 * value contract). Same shelf-packing SdfFont.cpp uses for its whole range, just for a handful of
	 * glyphs instead of all of them. */
	stbtt_fontinfo fontInfo;
	if (stbtt_InitFont(&fontInfo, fontData.data(), 0)) {
		float scale = stbtt_ScaleForPixelHeight(&fontInfo, BAKED_PIXEL_HEIGHT);

		constexpr uint32_t GLYPH_GAP = 2;
		uint32_t penX = 0;
		uint32_t penY = static_cast<uint32_t>(bakeResult);
		uint32_t rowHeight = 0;

		extraGlyphs.resize(EXTRA_CODEPOINT_COUNT);
		for (uint32_t i = 0; i < EXTRA_CODEPOINT_COUNT; ++i) {
			int codepoint = static_cast<int>(EXTRA_CODEPOINTS[i]);

			/* stbtt_GetCodepointBitmap silently falls back to glyph 0 (".notdef") for a codepoint
			 * the font doesn't contain, same as stbtt_FindGlyphIndex -- fine for the main
			 * FIRST_CODEPOINT/CODEPOINT_COUNT range, where every codepoint is expected to exist in
			 * virtually any font, but not here: an EXTRA_CODEPOINTS symbol frequently doesn't exist
			 * in a given font, and unlike Roboto-Regular.ttf's conveniently empty .notdef, plenty of
			 * fonts (DejaVu Sans included) draw a visible placeholder box for it. Left unguarded,
			 * that box would get baked and shown in place of a genuinely absent icon instead of
			 * nothing -- checked explicitly here so a missing symbol reliably skips baking (the
			 * codepoint is still registered by getGlyph, just zero-sized, like any other inkless
			 * entry) rather than silently drawing someone else's icon in wrong-shaped disguise. */
			int width = 0;
			int height = 0;
			int xoff = 0;
			int yoff = 0;
			unsigned char* bitmap = stbtt_FindGlyphIndex(&fontInfo, codepoint) != 0
					? stbtt_GetCodepointBitmap(&fontInfo, scale, scale, codepoint, &width, &height, &xoff, &yoff)
					: nullptr;

			int advanceWidth = 0;
			int leftSideBearing = 0;
			stbtt_GetCodepointHMetrics(&fontInfo, codepoint, &advanceWidth, &leftSideBearing);
			extraGlyphs[i].advance = static_cast<float>(advanceWidth) * scale;

			if (!bitmap || width <= 0 || height <= 0) {
				/* No outline for this symbol in this font -- advance still applies, the rest of the
				 * glyph stays zero-sized so getGlyph/draw skip its (empty) quad safely, same as an
				 * inkless codepoint in the main range. */
				if (bitmap) {
					stbtt_FreeBitmap(bitmap, nullptr);
				}
				continue;
			}

			if (static_cast<uint32_t>(width) > ATLAS_SIZE || static_cast<uint32_t>(height) > ATLAS_SIZE) {
				std::cerr << "[gl2d] skipped extra symbol U+" << std::hex << static_cast<uint32_t>(EXTRA_CODEPOINTS[i])
						<< std::dec << " (" << width << "x" << height << " is larger than the " << ATLAS_SIZE << "x"
						<< ATLAS_SIZE << " atlas): " << path << std::endl;
				stbtt_FreeBitmap(bitmap, nullptr);
				continue;
			}

			if (penX + static_cast<uint32_t>(width) > ATLAS_SIZE) {
				penX = 0;
				penY += rowHeight + GLYPH_GAP;
				rowHeight = 0;
			}

			if (penY + static_cast<uint32_t>(height) > ATLAS_SIZE) {
				std::cerr << "[gl2d] skipped extra symbol U+" << std::hex << static_cast<uint32_t>(EXTRA_CODEPOINTS[i])
						<< std::dec << " (no room left in the atlas): " << path << std::endl;
				stbtt_FreeBitmap(bitmap, nullptr);
				continue;
			}

			for (int row = 0; row < height; ++row) {
				for (int col = 0; col < width; ++col) {
					size_t dst = static_cast<size_t>(penY + static_cast<uint32_t>(row)) * ATLAS_SIZE +
							(penX + static_cast<uint32_t>(col));
					atlasBitmap[dst] = bitmap[static_cast<size_t>(row) * width + col];
				}
			}

			extraGlyphs[i].texCoordMin = Vec2(static_cast<float>(penX) / static_cast<float>(ATLAS_SIZE),
					static_cast<float>(penY) / static_cast<float>(ATLAS_SIZE));
			extraGlyphs[i].texCoordMax =
					Vec2(static_cast<float>(penX + static_cast<uint32_t>(width)) / static_cast<float>(ATLAS_SIZE),
							static_cast<float>(penY + static_cast<uint32_t>(height)) / static_cast<float>(ATLAS_SIZE));
			extraGlyphs[i].size = Vec2(static_cast<float>(width), static_cast<float>(height));
			extraGlyphs[i].bearing = Vec2(static_cast<float>(xoff), static_cast<float>(yoff));

			penX += static_cast<uint32_t>(width) + GLYPH_GAP;
			rowHeight = std::max(rowHeight, static_cast<uint32_t>(height));

			stbtt_FreeBitmap(bitmap, nullptr);
		}
	} else {
		std::cerr << "[gl2d] failed to parse font for extra symbols (arrows, bullet, checkmarks skipped): "
				<< path << std::endl;
	}

	/* stbtt_BakeFontBitmap and the EXTRA_CODEPOINTS loop above both write into atlasBitmap directly
	 * (the latter into rows the former left unused), so it's uploaded once here, complete. Filled as
	 * a single-channel coverage bitmap, uploaded as-is into a Format::Alpha texture: it samples as
	 * (1, 1, 1, coverage), so the shared shader's v_Color * texture(...) multiply lands glyph
	 * coverage in alpha and takes the color from the vertex, matching the
	 * GL_SRC_ALPHA/GL_ONE_MINUS_SRC_ALPHA blending every other quad already draws with. Expanding it
	 * to opaque-white RGBA here would sample identically for four times the VRAM and four times the
	 * upload. */
	texture = std::make_shared<Texture2D>(ATLAS_SIZE, ATLAS_SIZE, Texture2D::Format::Alpha);
	texture->setData(atlasBitmap.data(), static_cast<uint32_t>(atlasBitmap.size()));
}

bool Font::isValid() const {
	return texture != nullptr && texture->isValid();
}

const Font::Glyph* Font::getGlyph(char32_t codepoint) const {
	/* Checked against glyphs.size(), not CODEPOINT_COUNT: a font that failed to load returns early
	 * from the constructor before glyphs.resize(CODEPOINT_COUNT) runs, leaving it empty -- a
	 * codepoint within [FIRST_CODEPOINT, FIRST_CODEPOINT + CODEPOINT_COUNT) would otherwise index
	 * past the end of that empty vector. Unreachable through Text::draw, which checks isValid()
	 * first, but not through a direct call on an invalid Font. */
	if (codepoint >= FIRST_CODEPOINT && codepoint - FIRST_CODEPOINT < glyphs.size()) {
		return &glyphs[codepoint - FIRST_CODEPOINT];
	}

	/* EXTRA_CODEPOINTS aren't contiguous with FIRST_CODEPOINT or with each other, so they can't be
	 * looked up by subtraction like the range above -- a linear scan is fine at this size (a handful
	 * of symbols), and this fallback only runs once the range lookup above has already missed, which
	 * is rare (most rendered text is ASCII/Latin-1). extraGlyphs.size() rather than
	 * EXTRA_CODEPOINT_COUNT for the same reason as glyphs.size() above: it's left empty by a font
	 * that failed to load, or whose extras failed to parse. */
	for (size_t i = 0; i < extraGlyphs.size(); ++i) {
		if (EXTRA_CODEPOINTS[i] == codepoint) {
			return &extraGlyphs[i];
		}
	}

	return nullptr;
}

const std::shared_ptr<Texture2D>& Font::getTexture() const {
	return texture;
}

float Font::getLineHeight() const {
	return lineHeight;
}

float Font::getAscent() const {
	return ascent;
}

float Font::getDescent() const {
	return descent;
}

} /* namespace gl2d */
