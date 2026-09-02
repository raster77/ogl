#ifndef FONT_HPP_
#define FONT_HPP_

#include "gl2d/Math.hpp"
#include "gl2d/Texture.hpp"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace gl2d {

/**
 * @brief A TrueType font, baked into a single texture atlas via stb_truetype, used by `Text`.
 *
 * Only codepoints `FIRST_CODEPOINT` to `FIRST_CODEPOINT + CODEPOINT_COUNT - 1` are baked, at a
 * fixed pixel size (`BAKED_PIXEL_HEIGHT`): `Text::setCharacterSize` reaches any other size by
 * scaling this baked geometry rather than rebaking, so very large character sizes blur like an
 * upscaled bitmap font instead of staying crisp. That range is printable ASCII plus Latin-1
 * Supplement (through `U+00FF`/`'ÿ'`), covering accented Western European letters (é, à, ù, ç, ü,
 * ...) alongside plain ASCII; it wastes a handful of atlas slots on Latin-1's non-printable
 * `U+0080`-`U+009F` block (baked the same harmless way an unbaked/inkless codepoint like `' '`
 * already is) rather than special-casing a gap in an otherwise contiguous range. A codepoint outside
 * it is silently skipped by `Text`, the same as any other unbaked one.
 *
 * The atlas belongs to the OpenGL context that was current when it was baked, and follows the same
 * destruction-order rule as any `Texture2D`: destroy every `Font` before the `RenderWindow` that owns
 * the context.
 */
class Font {
public:
	/** @brief First codepoint baked into the atlas (`' '`). */
	static constexpr char32_t FIRST_CODEPOINT = 32;

	/** @brief Number of codepoints baked into the atlas: printable ASCII plus Latin-1 Supplement, up
	 * to and including `U+00FF`/`'ÿ'`. */
	static constexpr uint32_t CODEPOINT_COUNT = 224;

	/**
	 * @brief Pixel height glyphs are baked at.
	 *
	 * `Text` scales this baked geometry by `characterSize / BAKED_PIXEL_HEIGHT` to reach any
	 * requested character size, rather than rebaking a new atlas per size.
	 */
	static constexpr float BAKED_PIXEL_HEIGHT = 48.0f;

	/** @brief Width and height of the square atlas texture glyphs are baked into. */
	static constexpr uint32_t ATLAS_SIZE = 512;

	/**
	 * @brief Metrics and atlas placement of one baked glyph, all in pixels at `BAKED_PIXEL_HEIGHT`.
	 */
	struct Glyph {
		/** @brief Top-left texture coordinate of this glyph in the atlas. */
		Vec2 texCoordMin;

		/** @brief Bottom-right texture coordinate of this glyph in the atlas. */
		Vec2 texCoordMax;

		/** @brief Quad width and height. */
		Vec2 size;

		/** @brief Offset from the pen position to the quad's top-left corner. */
		Vec2 bearing;

		/** @brief Horizontal distance to move the pen forward after this glyph. */
		float advance;
	};

	/**
	 * @brief Loads a TrueType font and bakes its printable ASCII/Latin-1 range into an atlas texture.
	 *
	 * On failure -- an unreadable file, or glyphs that don't fit `ATLAS_SIZE` -- an error is logged
	 * to `std::cerr` and the font is left invalid (see `isValid`).
	 *
	 * @param path Path to a `.ttf` file.
	 */
	explicit Font(const std::string& path);

	/**
	 * @brief Tells whether this font loaded and baked successfully.
	 *
	 * @return `true` if `getGlyph`/`getTexture` are safe to use for rendering, `false` if loading
	 * failed.
	 */
	bool isValid() const;

	/**
	 * @brief Gets the glyph baked for a codepoint.
	 *
	 * @param codepoint Unicode codepoint to look up.
	 * @return The glyph's metrics and atlas placement, or `nullptr` if the codepoint falls outside
	 * the baked codepoint range.
	 */
	const Glyph* getGlyph(char32_t codepoint) const;

	/**
	 * @brief Gets the atlas texture every glyph quad samples.
	 *
	 * @return The baked atlas texture, or an empty pointer if loading failed.
	 */
	const std::shared_ptr<Texture2D>& getTexture() const;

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

	/**
	 * @brief Gets the baseline's distance from the bottom of a line.
	 *
	 * @return Descent, in pixels, at `BAKED_PIXEL_HEIGHT` -- negative (the bottom of a line sits
	 * below the baseline), matching the sign `stbtt_GetScaledFontVMetrics` returns and `getLineHeight`
	 * already relies on (`lineHeight = ascent - descent + lineGap`).
	 */
	float getDescent() const;

private:
	std::shared_ptr<Texture2D> texture;
	std::vector<Glyph> glyphs;
	float lineHeight;
	float ascent;
	float descent;
};

} /* namespace gl2d */

#endif /* FONT_HPP_ */
