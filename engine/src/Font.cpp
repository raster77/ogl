#include "gl2d/Font.hpp"

#include <stb_truetype.h>

#include <fstream>
#include <iostream>

namespace gl2d {

Font::Font(const std::string& path) : lineHeight(0.0f), ascent(0.0f) {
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

	float descent = 0.0f;
	float lineGap = 0.0f;
	stbtt_GetScaledFontVMetrics(fontData.data(), 0, BAKED_PIXEL_HEIGHT, &ascent, &descent, &lineGap);
	lineHeight = ascent - descent + lineGap;

	/* stbtt_BakeFontBitmap fills a single-channel coverage bitmap; expanded here to RGBA (white,
	 * alpha = coverage) so the shared shader's v_Color * texture(...) multiply lands glyph coverage
	 * in alpha, matching the GL_SRC_ALPHA/GL_ONE_MINUS_SRC_ALPHA blending every other quad already
	 * draws with. Kept out of Texture2D, which has no notion of single-channel-as-alpha swizzling. */
	std::vector<uint8_t> atlasRgba(static_cast<size_t>(ATLAS_SIZE) * ATLAS_SIZE * 4);
	for (size_t i = 0; i < atlasBitmap.size(); ++i) {
		atlasRgba[i * 4 + 0] = 255;
		atlasRgba[i * 4 + 1] = 255;
		atlasRgba[i * 4 + 2] = 255;
		atlasRgba[i * 4 + 3] = atlasBitmap[i];
	}

	texture = std::make_shared<Texture2D>(ATLAS_SIZE, ATLAS_SIZE);
	texture->setData(atlasRgba.data(), static_cast<uint32_t>(atlasRgba.size()));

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
}

bool Font::isValid() const {
	return texture != nullptr && texture->isValid();
}

const Font::Glyph* Font::getGlyph(char32_t codepoint) const {
	if (codepoint < FIRST_CODEPOINT || codepoint >= FIRST_CODEPOINT + CODEPOINT_COUNT) {
		return nullptr;
	}

	return &glyphs[codepoint - FIRST_CODEPOINT];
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

} /* namespace gl2d */
