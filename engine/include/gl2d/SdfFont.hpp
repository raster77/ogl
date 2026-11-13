#ifndef SDFFONT_HPP_
#define SDFFONT_HPP_

#include "gl2d/ApiExport.hpp"

#include "gl2d/Math.hpp"
#include "gl2d/Shader.hpp"
#include "gl2d/Texture.hpp"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace gl2d {

/**
 * @brief A TrueType font, baked into a signed-distance-field texture atlas via stb_truetype, used
 * by `SdfText`.
 *
 * Unlike `Font`, which bakes a plain coverage bitmap and must rebake (or blur, if scaled) to stay
 * crisp at another size, this stores a *distance* to each glyph's outline in the atlas's alpha
 * channel. `SdfText`'s shader reconstructs a crisp edge from that distance at any render size with
 * one `smoothstep`, and the same distance field gives it an outline "for free" (a second, wider
 * threshold) with no extra baking or geometry. It coexists with `Font` rather than replacing it: a
 * bitmap font stays simpler and cheaper for small, static text that never scales -- and, unlike
 * `SdfFont`, doesn't lose to it there. This is a *single-channel* distance field (what
 * `stbtt_GetGlyphSDF` bakes; `stb_truetype` has no multi-channel/MSDF baker), which reconstructs
 * sharp corners and thin strokes worse than plain coverage antialiasing does once a glyph is shown
 * well below `BAKED_PIXEL_HEIGHT` -- compared side by side at 14px, `SdfText` comes out *softer*
 * than the same string through `Text`: every stem carries a one-pixel halo where the bitmap's is
 * fully opaque, which is the price of reconstructing an edge from a minified distance field. It no
 * longer comes out fainter as well; that was two separate defects, the shader's compositing and
 * mipmapping the atlas, both since fixed -- see the note on the atlas upload in `SdfFont.cpp` for
 * why a clamped distance field must not be mipmapped. Reserve `SdfText` for text that benefits
 * from its actual advantages -- staying crisp under animation/scaling, and the free outline --
 * rather than small static labels.
 *
 * Only codepoints `FIRST_CODEPOINT` to `FIRST_CODEPOINT + CODEPOINT_COUNT - 1` are baked, at a
 * fixed pixel size (`BAKED_PIXEL_HEIGHT`) -- `SdfText::setCharacterSize` reaches any other size by
 * scaling this baked geometry, the same convention `Font`/`Text` use, except the *result* stays
 * crisp here because the shader thresholds a distance field instead of sampling pre-rasterized
 * coverage. That range is printable ASCII plus Latin-1 Supplement (see `Font`'s class Doxygen for
 * exactly what it covers and why), plus `EXTRA_CODEPOINTS`' handful of UI symbols, baked the same
 * way `Font` bakes its own copy of that set; a codepoint outside both is silently skipped by
 * `SdfText`.
 *
 * The atlas belongs to the OpenGL context that was current when it was baked, and so does the
 * shader `SdfText` draws with (owned here, one program per `SdfFont`, rather than shared as a
 * lazily-constructed static -- a static's destruction order relative to whichever `RenderWindow`
 * owns the context is not guaranteed, and this class already owns one GL resource with that
 * constraint): destroy every `SdfFont` before the `RenderWindow` that owns the context, exactly
 * like `Font`.
 *
 * Only a TrueType (glyf-outline) font works here. A CFF-outline OpenType font ("OTTO" magic, as
 * .otf commonly is) is rejected -- verified, not a guess -- because this vendored stb_truetype's
 * `stbtt_GetGlyphSDF` bakes its glyphs into garbled block artifacts instead of letterforms, even
 * though `Font`'s `stbtt_BakeFontBitmap` rasterizes the exact same file correctly (a different code
 * path with no such bug). `isValid` is `false` for a rejected font, same as any other bake failure.
 */
class GL2D_API SdfFont {
public:
	/** @brief First codepoint baked into the atlas (`' '`). */
	static constexpr char32_t FIRST_CODEPOINT = 32;

	/** @brief Number of codepoints baked into the atlas: printable ASCII plus Latin-1 Supplement, up
	 * to and including `U+00FF`/`'ÿ'`. */
	static constexpr uint32_t CODEPOINT_COUNT = 224;

	/**
	 * @brief Pixel height glyphs are baked at.
	 *
	 * `SdfText` scales this baked geometry by `characterSize / BAKED_PIXEL_HEIGHT` to reach any
	 * requested character size, rather than rebaking a new atlas per size -- unlike `Font`, the
	 * distance field stays crisp under that scaling instead of blurring like upscaled coverage.
	 */
	static constexpr float BAKED_PIXEL_HEIGHT = 48.0f;

	/** @brief Width and height of the square atlas texture glyphs are baked into.
	 *
	 * Larger than `Font::ATLAS_SIZE` for the same codepoint range: every glyph here carries `PADDING`
	 * pixels of margin on each side plus the shelf packer's gap, which `Font`'s tightly-packed
	 * coverage bitmap doesn't pay for.
	 */
	static constexpr uint32_t ATLAS_SIZE = 1024;

	/**
	 * @brief Padding, in baked pixels, of distance field kept around each glyph's outline.
	 *
	 * Distance values beyond this many pixels from the outline saturate at 0 or 255; `SdfText`'s
	 * outline thickness is clamped to stay within this range, past which the field no longer carries
	 * useful distance information (see `PIXEL_DIST_SCALE`).
	 */
	static constexpr int PADDING = 6;

	/** @brief Alpha value stored at the glyph's exact outline (the `smoothstep` threshold). */
	static constexpr uint8_t ONEDGE_VALUE = 128;

	/**
	 * @brief How much the baked alpha value changes per baked pixel of distance from the outline.
	 *
	 * Lets `SdfText` convert an outline thickness in baked pixels to the alpha-space offset its
	 * shader thresholds against: `thicknessPixels * PIXEL_DIST_SCALE / 255`.
	 */
	static constexpr float PIXEL_DIST_SCALE = static_cast<float>(ONEDGE_VALUE) / static_cast<float>(PADDING);

	/**
	 * @brief Extra symbols baked individually alongside the `FIRST_CODEPOINT`/`CODEPOINT_COUNT`
	 * Latin-1 range -- the same set `Font::EXTRA_CODEPOINTS` bakes, packed here as SDF glyphs instead
	 * of coverage bitmaps, into the same shelf packer that already lays out the main range (see
	 * `SdfFont.cpp`) rather than a `stbtt_BakeFontBitmap`-sized leftover row, since this class has no
	 * such bake call to leave rows unused in the first place.
	 *
	 * Whether one of these actually shows ink depends entirely on the loaded font, exactly as for
	 * `Font::EXTRA_CODEPOINTS` -- see its Doxygen for which of them `assets/Roboto-Regular.ttf` and
	 * `assets/dejavu-sans.condensed.ttf` actually cover. A codepoint the loaded font has no glyph for
	 * -- checked via `stbtt_FindGlyphIndex` before baking, not inferred from an empty bitmap -- still
	 * gets a valid `getGlyph` entry, zero-sized like any other inkless codepoint, rather than `nullptr`
	 * or a failed `SdfFont`: `stbtt_GetCodepointSDF` silently substitutes glyph 0 (`.notdef`) for a
	 * codepoint the font lacks, same as `stbtt_GetCodepointBitmap` does for `Font`, and plenty of fonts
	 * draw a visible placeholder box for it rather than leaving it empty.
	 */
	static constexpr char32_t EXTRA_CODEPOINTS[] = {
		U'▲', U'▼', U'◀', U'▶',
		U'←', U'→', U'↑', U'↓',
		U'↻', U'↺',
		U'✓', U'✗',
		U'⚠', U'ⓘ',
		U'⚙',
		U'⌕',
		U'★', U'☆',
		U'☑', U'☐',
		U'•',
		U'−', U'≤', U'≥', U'≠',
	};

	/** @brief Number of symbols in `EXTRA_CODEPOINTS`. */
	static constexpr uint32_t EXTRA_CODEPOINT_COUNT = sizeof(EXTRA_CODEPOINTS) / sizeof(EXTRA_CODEPOINTS[0]);

	/**
	 * @brief Metrics and atlas placement of one baked glyph, all in pixels at `BAKED_PIXEL_HEIGHT`.
	 */
	struct Glyph {
		/** @brief Top-left texture coordinate of this glyph in the atlas. */
		Vec2 texCoordMin;

		/** @brief Bottom-right texture coordinate of this glyph in the atlas. */
		Vec2 texCoordMax;

		/** @brief Quad width and height, including the distance field padding. */
		Vec2 size;

		/** @brief Offset from the pen position to the quad's top-left corner. */
		Vec2 bearing;

		/** @brief Horizontal distance to move the pen forward after this glyph. */
		float advance;
	};

	/**
	 * @brief Loads a TrueType font and bakes its printable ASCII/Latin-1 range into an SDF atlas.
	 *
	 * On failure -- an unreadable file, glyphs that don't fit `ATLAS_SIZE`, or the SDF shader
	 * failing to compile -- an error is logged to `std::cerr` and the font is left invalid (see
	 * `isValid`).
	 *
	 * @param path Path to a `.ttf`/`.otf` file, UTF-8 encoded (also on Windows).
	 */
	explicit SdfFont(const std::string& path);

	/**
	 * @brief Tells whether this font loaded and baked successfully.
	 *
	 * @return `true` if `getGlyph`/`getTexture`/`getShader` are safe to use for rendering, `false`
	 * if loading failed.
	 */
	bool isValid() const;

	/**
	 * @brief Gets the glyph baked for a codepoint.
	 *
	 * @param codepoint Unicode codepoint to look up.
	 * @return The glyph's metrics and atlas placement, or `nullptr` if the codepoint falls outside
	 * the baked `FIRST_CODEPOINT`/`CODEPOINT_COUNT` range and isn't one of `EXTRA_CODEPOINTS` either.
	 */
	const Glyph* getGlyph(char32_t codepoint) const;

	/**
	 * @brief Gets the atlas texture every glyph quad samples.
	 *
	 * @return The baked SDF atlas texture, or an empty pointer if loading failed.
	 */
	const std::shared_ptr<Texture2D>& getTexture() const;

	/**
	 * @brief Gets the shader `SdfText` draws this font's glyphs with.
	 *
	 * @return The SDF shader, or an empty pointer if loading failed.
	 */
	const std::shared_ptr<Shader>& getShader() const;

	/**
	 * @brief Gets the vertical distance between two consecutive lines' baselines.
	 *
	 * @return Line height, in pixels, at `BAKED_PIXEL_HEIGHT`.
	 */
	float getLineHeight() const;

	/**
	 * @brief Gets the baseline's distance from the top of a line.
	 *
	 * @return Ascent, in pixels, at `BAKED_PIXEL_HEIGHT`.
	 */
	float getAscent() const;

private:
	std::shared_ptr<Texture2D> texture;
	std::shared_ptr<Shader> shader;
	std::vector<Glyph> glyphs;
	std::vector<Glyph> extraGlyphs;
	float lineHeight;
	float ascent;
};

} /* namespace gl2d */

#endif /* SDFFONT_HPP_ */
