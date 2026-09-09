#include "gl2d/SdfFont.hpp"

#include "gl2d/RenderWindow.hpp"

#include <stb_truetype.h>

#include <algorithm>
#include <fstream>
#include <iostream>
#include <string>

namespace gl2d {

namespace {

/* Fragment-only shader for SdfText: reuses RenderWindow::getDefaultVertexSource() for the vertex
 * stage (matching the layout(location = 0..3) attributes RenderStates documents), so this file only
 * needs to provide the fragment stage. u_Texture's alpha channel carries a signed distance to the
 * glyph outline (0 = far outside, ONEDGE_VALUE/255 = exactly on the outline, 255 = far inside), the
 * same convention Font's coverage-in-alpha atlas uses for its shared shader's v_Color * texture(...)
 * multiply, except thresholded here instead of used directly. That threshold is not spelled out as a
 * literal below: sdfFragmentSource() injects it as ONEDGE from the same ONEDGE_VALUE the bake uses,
 * so the two sides cannot drift apart if the bake's on-edge value is ever retuned.
 *
 * fwidth(distance) sizes the smoothstep band from the screen-space rate of change of the distance
 * value rather than a fixed constant, so the edge stays exactly one pixel wide (crisp, not blurry or
 * aliased) at any render size or camera zoom -- the whole reason to prefer this over Font for text
 * that scales. u_OutlineWidth reuses the same distance field for a second, wider threshold: the two
 * coverages are then composited as "fill over outline", which draws a ring around the glyph with no
 * extra geometry or bake step. u_OutlineWidth == 0 collapses the two thresholds together, and
 * outlineColor's alpha is 0 by default, so the composite reduces to the fill alone -- no visible
 * outline, matching the disabled default.
 *
 * The composite is deliberately written in *straight* (non-premultiplied) alpha, because the pipeline
 * blends the result with GL_SRC_ALPHA/GL_ONE_MINUS_SRC_ALPHA afterwards: dividing the summed
 * premultiplied color back out by the summed alpha is what keeps the antialiased rim from being
 * darkened by its own coverage a second time at blend stage. With no outline it collapses to exactly
 * vec4(v_Color.rgb, v_Color.a * fillAlpha) -- i.e. the same antialiasing Text gets from the shared
 * shader's v_Color * texture(...) multiply. */
static const char* SDF_FRAGMENT_BODY = R"(
layout(location = 0) out vec4 o_Color;

in vec4 v_Color;
in vec2 v_TexCoord;

uniform sampler2D u_Texture;
uniform vec4 u_OutlineColor;
uniform float u_OutlineWidth;

void main()
{
	float distance = texture(u_Texture, v_TexCoord).a;
	float smoothing = fwidth(distance);

	float fillAlpha = smoothstep(ONEDGE - smoothing, ONEDGE + smoothing, distance);

	float outlineEdge = ONEDGE - u_OutlineWidth;
	float outlineAlpha = smoothstep(outlineEdge - smoothing, outlineEdge + smoothing, distance);

	vec4 fill = vec4(v_Color.rgb, v_Color.a * fillAlpha);
	vec4 outline = vec4(u_OutlineColor.rgb, u_OutlineColor.a * outlineAlpha);

	float alpha = fill.a + outline.a * (1.0 - fill.a);
	vec3 rgb = (alpha > 0.0)
			? (fill.rgb * fill.a + outline.rgb * outline.a * (1.0 - fill.a)) / alpha
			: v_Color.rgb;

	o_Color = vec4(rgb, alpha);
}
)";

/**
 * @brief Builds the SdfText fragment shader source, with the on-edge threshold baked in.
 *
 * @return The full fragment stage source, ready for `Shader`.
 */
static std::string sdfFragmentSource() {
	return std::string("#version 330 core\n\nconst float ONEDGE = ")
			+ std::to_string(static_cast<float>(SdfFont::ONEDGE_VALUE) / 255.0f) + ";\n"
			+ SDF_FRAGMENT_BODY;
}

} /* namespace */

SdfFont::SdfFont(const std::string& path) : lineHeight(0.0f), ascent(0.0f) {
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

	stbtt_fontinfo fontInfo;
	if (!stbtt_InitFont(&fontInfo, fontData.data(), 0)) {
		std::cerr << "[gl2d] failed to parse font: " << path << std::endl;
		return;
	}

	/* stbtt_InitFont leaves fontInfo.cff at its zero-size default unless it found a "CFF " table,
	 * which only a CFF-outline OpenType font ("OTTO" magic, as opposed to a glyf-outline TrueType/
	 * OpenType font) has -- the one public, documented way to tell the two apart after the fact. This
	 * vendored stb_truetype's stbtt_GetGlyphSDF corrupts CFF glyphs (verified: Fluctuation.otf bakes
	 * to garbled block artifacts instead of letterforms, while the exact same file rasterizes fine
	 * through Font's stbtt_BakeFontBitmap, and any TrueType font SDF-bakes cleanly) -- rejected here
	 * rather than silently baking broken glyphs into the atlas. */
	if (fontInfo.cff.size > 0) {
		std::cerr << "[gl2d] font uses CFF outlines (OpenType \"OTTO\"), which this stb_truetype's "
				"stbtt_GetGlyphSDF bakes incorrectly -- use a TrueType (glyf-outline) font with SdfFont "
				"instead (Font/Text has no such restriction): " << path << std::endl;
		return;
	}

	float scale = stbtt_ScaleForPixelHeight(&fontInfo, BAKED_PIXEL_HEIGHT);

	int ascentUnscaled = 0;
	int descentUnscaled = 0;
	int lineGapUnscaled = 0;
	stbtt_GetFontVMetrics(&fontInfo, &ascentUnscaled, &descentUnscaled, &lineGapUnscaled);
	ascent = static_cast<float>(ascentUnscaled) * scale;
	lineHeight = static_cast<float>(ascentUnscaled - descentUnscaled + lineGapUnscaled) * scale;

	std::vector<uint8_t> atlasAlpha(static_cast<size_t>(ATLAS_SIZE) * ATLAS_SIZE, 0);
	glyphs.resize(CODEPOINT_COUNT);

	/* Simple shelf packer: stbtt_GetCodepointSDF has no font-wide equivalent to
	 * stbtt_BakeFontBitmap (Font.cpp), so this class owns packing, one glyph bitmap at a time. A
	 * gap between glyphs keeps GL_LINEAR sampling at a quad's texCoord edge from picking up a
	 * neighboring glyph's texels. One pixel is all bilinear filtering can reach across; the second is
	 * slack, at a cost of two rows/columns per glyph in a 1024x1024 atlas -- and it is well short of a
	 * neighbor's own glyph shape either way, which starts at least PADDING pixels past its cell's
	 * edge. */
	constexpr uint32_t GLYPH_GAP = 2;
	uint32_t penX = 0;
	uint32_t penY = 0;
	uint32_t rowHeight = 0;
	bool packingFailed = false;

	for (uint32_t i = 0; i < CODEPOINT_COUNT && !packingFailed; ++i) {
		int codepoint = static_cast<int>(FIRST_CODEPOINT + i);

		int width = 0;
		int height = 0;
		int xoff = 0;
		int yoff = 0;
		unsigned char* sdfBitmap = stbtt_GetCodepointSDF(&fontInfo, scale, codepoint, PADDING, ONEDGE_VALUE,
				PIXEL_DIST_SCALE, &width, &height, &xoff, &yoff);

		int advanceWidth = 0;
		int leftSideBearing = 0;
		stbtt_GetCodepointHMetrics(&fontInfo, codepoint, &advanceWidth, &leftSideBearing);
		glyphs[i].advance = static_cast<float>(advanceWidth) * scale;

		if (!sdfBitmap || width <= 0 || height <= 0) {
			/* A codepoint with no outline (e.g. ' ') has no SDF bitmap; advance still applies, the
			 * rest of the glyph stays zero-sized so getGlyph/draw skip its (empty) quad safely. */
			if (sdfBitmap) {
				stbtt_FreeSDF(sdfBitmap, nullptr);
			}
			continue;
		}

		/* Checked before the shelf logic below, which can only move a glyph to a fresh row: a glyph
		 * wider than the whole atlas would still not fit after that reset, and the copy loop further
		 * down would run past the end of its row -- and, on the last row, past the end of atlasAlpha.
		 * Unreachable at the current constants (a 48px bake plus PADDING on each side stays around
		 * 60px, against a 1024px atlas), but BAKED_PIXEL_HEIGHT, PADDING and ATLAS_SIZE are three
		 * public constants that can be re-tuned independently. The height half is what the shelf
		 * check below would catch anyway (penY is 0 on the first row); it is stated here so the two
		 * dimensions fail the same way, with the message that names the actual cause. */
		if (static_cast<uint32_t>(width) > ATLAS_SIZE || static_cast<uint32_t>(height) > ATLAS_SIZE) {
			std::cerr << "[gl2d] failed to bake SDF atlas (a " << width << "x" << height
					<< " glyph is larger than the " << ATLAS_SIZE << "x" << ATLAS_SIZE << " atlas): "
					<< path << std::endl;
			stbtt_FreeSDF(sdfBitmap, nullptr);
			packingFailed = true;
			break;
		}

		if (penX + static_cast<uint32_t>(width) > ATLAS_SIZE) {
			penX = 0;
			penY += rowHeight + GLYPH_GAP;
			rowHeight = 0;
		}

		if (penY + static_cast<uint32_t>(height) > ATLAS_SIZE) {
			std::cerr << "[gl2d] failed to bake SDF atlas (glyphs did not fit): " << path << std::endl;
			stbtt_FreeSDF(sdfBitmap, nullptr);
			packingFailed = true;
			break;
		}

		for (int row = 0; row < height; ++row) {
			for (int col = 0; col < width; ++col) {
				size_t dst = static_cast<size_t>(penY + static_cast<uint32_t>(row)) * ATLAS_SIZE +
						(penX + static_cast<uint32_t>(col));
				atlasAlpha[dst] = sdfBitmap[static_cast<size_t>(row) * width + col];
			}
		}

		glyphs[i].texCoordMin = Vec2(static_cast<float>(penX) / static_cast<float>(ATLAS_SIZE),
				static_cast<float>(penY) / static_cast<float>(ATLAS_SIZE));
		glyphs[i].texCoordMax = Vec2(static_cast<float>(penX + static_cast<uint32_t>(width)) / static_cast<float>(ATLAS_SIZE),
				static_cast<float>(penY + static_cast<uint32_t>(height)) / static_cast<float>(ATLAS_SIZE));
		glyphs[i].size = Vec2(static_cast<float>(width), static_cast<float>(height));
		glyphs[i].bearing = Vec2(static_cast<float>(xoff), static_cast<float>(yoff));

		penX += static_cast<uint32_t>(width) + GLYPH_GAP;
		rowHeight = std::max(rowHeight, static_cast<uint32_t>(height));

		stbtt_FreeSDF(sdfBitmap, nullptr);
	}

	if (packingFailed) {
		glyphs.clear();
		return;
	}

	/* EXTRA_CODEPOINTS continue into the same shelf packer, picking up exactly where the main range's
	 * penX/penY/rowHeight left off -- there's no stbtt_BakeFontBitmap call here to leave a leftover
	 * row behind the way Font.cpp's does, since every glyph in this class, main range or extra, is
	 * already packed one at a time. Unlike the main range, a missing extra symbol is expected (see
	 * EXTRA_CODEPOINTS' Doxygen) and non-fatal: it's skipped rather than failing the whole font, the
	 * same tolerance Font.cpp gives its own copy of this set. */
	extraGlyphs.resize(EXTRA_CODEPOINT_COUNT);
	for (uint32_t i = 0; i < EXTRA_CODEPOINT_COUNT; ++i) {
		int codepoint = static_cast<int>(EXTRA_CODEPOINTS[i]);

		/* stbtt_GetCodepointSDF silently falls back to glyph 0 (".notdef") for a codepoint the font
		 * doesn't contain, same as stbtt_GetCodepointBitmap -- guarded here for the same reason
		 * Font.cpp guards its own copy of this set: an EXTRA_CODEPOINTS symbol frequently doesn't
		 * exist in a given font, and unlike a font whose .notdef happens to be empty, plenty of fonts
		 * draw a visible placeholder box for it. */
		if (stbtt_FindGlyphIndex(&fontInfo, codepoint) == 0) {
			continue;
		}

		int width = 0;
		int height = 0;
		int xoff = 0;
		int yoff = 0;
		unsigned char* sdfBitmap = stbtt_GetCodepointSDF(&fontInfo, scale, codepoint, PADDING, ONEDGE_VALUE,
				PIXEL_DIST_SCALE, &width, &height, &xoff, &yoff);

		int advanceWidth = 0;
		int leftSideBearing = 0;
		stbtt_GetCodepointHMetrics(&fontInfo, codepoint, &advanceWidth, &leftSideBearing);
		extraGlyphs[i].advance = static_cast<float>(advanceWidth) * scale;

		if (!sdfBitmap || width <= 0 || height <= 0) {
			/* No outline for this symbol in this font -- advance still applies, the rest of the glyph
			 * stays zero-sized so getGlyph/draw skip its (empty) quad safely, same as an inkless
			 * codepoint in the main range. */
			if (sdfBitmap) {
				stbtt_FreeSDF(sdfBitmap, nullptr);
			}
			continue;
		}

		if (static_cast<uint32_t>(width) > ATLAS_SIZE || static_cast<uint32_t>(height) > ATLAS_SIZE) {
			std::cerr << "[gl2d] skipped extra symbol U+" << std::hex << static_cast<uint32_t>(EXTRA_CODEPOINTS[i])
					<< std::dec << " (" << width << "x" << height << " is larger than the " << ATLAS_SIZE << "x"
					<< ATLAS_SIZE << " atlas): " << path << std::endl;
			stbtt_FreeSDF(sdfBitmap, nullptr);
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
			stbtt_FreeSDF(sdfBitmap, nullptr);
			continue;
		}

		for (int row = 0; row < height; ++row) {
			for (int col = 0; col < width; ++col) {
				size_t dst = static_cast<size_t>(penY + static_cast<uint32_t>(row)) * ATLAS_SIZE +
						(penX + static_cast<uint32_t>(col));
				atlasAlpha[dst] = sdfBitmap[static_cast<size_t>(row) * width + col];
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

		stbtt_FreeSDF(sdfBitmap, nullptr);
	}

	/* Uploaded as-is into a Format::Alpha texture, for the same reason Font.cpp does with its
	 * coverage bitmap: it samples as (1, 1, 1, distance), so the SDF shader's texture(...).a still
	 * reads the baked distance and v_Color's tint multiplies cleanly, at a quarter of the 1024x1024
	 * atlas's VRAM (1 MB rather than 4) and a quarter of the upload. */
	texture = std::make_shared<Texture2D>(ATLAS_SIZE, ATLAS_SIZE, Texture2D::Format::Alpha);
	texture->setData(atlasAlpha.data(), static_cast<uint32_t>(atlasAlpha.size()));

	/* Deliberately *not* mipmapped, unlike almost any other minified texture. A mip level averages
	 * distances, and this field is clamped: everything past the SDF's spread reads 0 ("far outside"),
	 * so downsampling a thin stem averages its interior against saturated outside-values and drags the
	 * whole stem below the shader's edge threshold -- the stroke thins out and then disappears rather
	 * than softening. Coarse levels additionally average across GLYPH_GAP = 2, which is under a texel
	 * from mip 1 on, mixing neighbouring glyphs' fields into each other.
	 *
	 * Measured against the same string through bitmap Text (white on black, total coverage over
	 * "Handgloves 123 mixed Case"): mipmapped came out 28% *under* Text at both 12 and 14 px -- with
	 * not one fully opaque pixel in the whole string at 14 px -- while unmipmapped lands 12% over it,
	 * the mild fattening a 0.5-thresholded distance field is expected to show at that size. The gap
	 * closes as the glyph approaches BAKED_PIXEL_HEIGHT (-1% at 18 px, identical from 48 px up, where
	 * nothing is minified).
	 *
	 * The usual argument for mipmapping -- stability under motion -- points the same way here: sweeping
	 * a sub-pixel offset across one pixel, coverage wobbled 22% peak-to-peak mipmapped against 3.6%
	 * without at 12 px, and a continuous zoom from scale 1.0 to 0.2 wobbled 45% against 13%. Trilinear
	 * blends two levels of a clamped field, so the reconstructed edge shifts as the mip level slides;
	 * bilinear on the base level leaves the field smooth and the thresholded edge where it belongs,
	 * which is the property SdfFont exists for in the first place. */

	shader = std::make_shared<Shader>(RenderWindow::getDefaultVertexSource(), sdfFragmentSource());
	if (!shader->isValid()) {
		std::cerr << "[gl2d] failed to compile the SDF text shader: " << path << std::endl;
		texture.reset();
		glyphs.clear();
		extraGlyphs.clear();
	}
}

bool SdfFont::isValid() const {
	return texture != nullptr && texture->isValid() && shader != nullptr && shader->isValid();
}

const SdfFont::Glyph* SdfFont::getGlyph(char32_t codepoint) const {
	/* Checked against glyphs.size(), not CODEPOINT_COUNT -- see the identical comment on
	 * Font::getGlyph (Font.cpp): a font rejected before glyphs.resize(CODEPOINT_COUNT) runs (an
	 * unreadable file, a CFF font, glyphs that don't fit the atlas) leaves glyphs empty. */
	if (codepoint >= FIRST_CODEPOINT && codepoint - FIRST_CODEPOINT < glyphs.size()) {
		return &glyphs[codepoint - FIRST_CODEPOINT];
	}

	/* EXTRA_CODEPOINTS aren't contiguous with FIRST_CODEPOINT or with each other, so they can't be
	 * looked up by subtraction like the range above -- see the identical fallback on Font::getGlyph
	 * (Font.cpp). extraGlyphs.size() rather than EXTRA_CODEPOINT_COUNT for the same reason
	 * glyphs.size() is checked above: left empty by a font that failed to load or pack. */
	for (size_t i = 0; i < extraGlyphs.size(); ++i) {
		if (EXTRA_CODEPOINTS[i] == codepoint) {
			return &extraGlyphs[i];
		}
	}

	return nullptr;
}

const std::shared_ptr<Texture2D>& SdfFont::getTexture() const {
	return texture;
}

const std::shared_ptr<Shader>& SdfFont::getShader() const {
	return shader;
}

float SdfFont::getLineHeight() const {
	return lineHeight;
}

float SdfFont::getAscent() const {
	return ascent;
}

} /* namespace gl2d */
