#ifndef SDFTEXT_HPP_
#define SDFTEXT_HPP_

#include "gl2d/ApiExport.hpp"

#include "gl2d/Color.hpp"
#include "gl2d/Drawable.hpp"
#include "gl2d/Rect.hpp"
#include "gl2d/SdfFont.hpp"
#include "gl2d/Transformable.hpp"

#include <memory>
#include <string>

namespace gl2d {

/**
 * @brief A string of text rendered with an `SdfFont`, in the style of `Text` but staying crisp when
 * scaled up or animated, and supporting an outline with no extra geometry.
 *
 * That crispness advantage runs one way: well below `SdfFont::BAKED_PIXEL_HEIGHT`, this loses to
 * plain `Text` instead -- see `SdfFont`'s class Doxygen for why, and reach for `Text` there instead.
 *
 * Its local bounding box has `(0, 0)` at the top-left corner of the first line (see
 * `getLocalBounds`); combine with `Transformable::setOrigin` to rotate or scale around a different
 * pivot, e.g. its center. Only codepoints in the font's baked range render (`SdfFont::FIRST_CODEPOINT`/
 * `CODEPOINT_COUNT`, printable ASCII plus Latin-1 Supplement, plus `SdfFont::EXTRA_CODEPOINTS`' handful
 * of UI symbols); `'\n'` starts a new line, and any other unsupported codepoint is silently skipped --
 * exactly like `Text`.
 *
 * Each glyph quad draws through the font's own SDF shader (`SdfFont::getShader`), which
 * `RenderWindow::drawQuad` treats as a custom shader. Every glyph of one `SdfText` shares that
 * shader and that font's atlas, so they batch into a single draw call, as a `Text` of the same
 * string does -- the batch simply cannot extend past this text's own `draw`, since the next one
 * sets its own outline uniforms on that same shared shader (see `RenderWindow::draw`). What a whole
 * string costs, then, is one draw call, plus one more for whatever was batched before it: two
 * `SdfText` in a row are two draw calls, not one.
 */
class GL2D_API SdfText : public Drawable, public Transformable {
public:
	/**
	 * @brief Builds an empty text with no font set.
	 */
	SdfText();

	/**
	 * @brief Builds a text from a UTF-8 encoded string.
	 *
	 * @param font Font to render with.
	 * @param string UTF-8 encoded string to display.
	 * @param characterSize Character size, in pixels.
	 */
	SdfText(const std::shared_ptr<SdfFont>& font, const std::string& string, float characterSize = 30.0f);

	/**
	 * @brief Builds a text from a Unicode string.
	 *
	 * @param font Font to render with.
	 * @param string String to display, as the codepoints `Event::TextEntered` reports.
	 * @param characterSize Character size, in pixels.
	 */
	SdfText(const std::shared_ptr<SdfFont>& font, const std::u32string& string, float characterSize = 30.0f);

	/**
	 * @brief Sets the font this text renders with.
	 *
	 * @param newFont New font; an empty pointer clears it, drawing nothing.
	 */
	void setFont(const std::shared_ptr<SdfFont>& newFont);

	/**
	 * @brief Gets the font this text renders with.
	 *
	 * @return The current font, or an empty pointer if none is set.
	 */
	const std::shared_ptr<SdfFont>& getFont() const;

	/**
	 * @brief Sets the displayed string from UTF-8 encoded text; see the UTF-8 constructor.
	 *
	 * @param newString New UTF-8 encoded string; `'\n'` starts a new line.
	 */
	void setString(const std::string& newString);

	/**
	 * @brief Sets the displayed string.
	 *
	 * @param newString New string; `'\n'` starts a new line.
	 */
	void setString(const std::u32string& newString);

	/**
	 * @brief Gets the displayed string.
	 *
	 * @return The current string, as Unicode codepoints.
	 */
	const std::u32string& getString() const;

	/**
	 * @brief Sets the character size.
	 *
	 * @param newCharacterSize New character size, in pixels.
	 */
	void setCharacterSize(float newCharacterSize);

	/**
	 * @brief Gets the character size.
	 *
	 * @return The current character size, in pixels.
	 */
	float getCharacterSize() const;

	/**
	 * @brief Sets the fill color.
	 *
	 * @param newColor New fill color.
	 */
	void setColor(const Color& newColor);

	/**
	 * @brief Gets the fill color.
	 *
	 * @return The current fill color.
	 */
	const Color& getColor() const;

	/**
	 * @brief Sets the outline color.
	 *
	 * Only visible once `setOutlineThickness` is given a non-zero value.
	 *
	 * @param newColor New outline color.
	 */
	void setOutlineColor(const Color& newColor);

	/**
	 * @brief Gets the outline color.
	 *
	 * @return The current outline color.
	 */
	const Color& getOutlineColor() const;

	/**
	 * @brief Sets the outline thickness.
	 *
	 * The outline grows outward from each glyph's edge by this amount, in pixels at
	 * `SdfFont::BAKED_PIXEL_HEIGHT` (so it scales with `characterSize`, the same as the glyphs
	 * themselves). Unlike `RectangleShape`/`CircleShape`'s outline, this comes from the baked
	 * distance field rather than a duplicated, offset quad, so it costs nothing extra to enable --
	 * but it saturates past `SdfFont::PADDING` baked pixels, where the field stops carrying distance
	 * information; thicker outlines need a font baked with more padding. Zero (the default) draws no
	 * outline at all. A negative thickness is clamped to zero -- unlike the geometry-based shapes,
	 * the distance field has no well-defined "inward" side to grow into instead.
	 *
	 * @param newThickness New outline thickness, in baked pixels.
	 */
	void setOutlineThickness(float newThickness);

	/**
	 * @brief Gets the outline thickness.
	 *
	 * @return The current outline thickness, in baked pixels.
	 */
	float getOutlineThickness() const;

	/**
	 * @brief Gets the local bounding box of the whole string.
	 *
	 * Meant for centering or layout via `Transformable::setOrigin`, the same way `Text`'s does. Its
	 * `left`/`top` are always `(0, 0)`, the top-left corner of the first line; `getSize()` is the part
	 * layout code usually wants.
	 *
	 * This is an *advance* box, not an ink box: it spans the pen's travel, not the glyphs' own pixels,
	 * so a glyph with a negative left bearing, or one overhanging its own advance, can draw slightly
	 * outside it horizontally.
	 *
	 * @return Width (of the widest line) and height (one font line height per line), in pixels,
	 * at `(0, 0)`; zero-sized for an empty string or a text with no valid font set.
	 */
	FloatRect getLocalBounds() const;

	/**
	 * @brief Gets the text's bounding box in world space, for hit-testing/collision (a clickable
	 * label, say).
	 *
	 * `Transformable::getGlobalTransform()` applied to `getLocalBounds()`, so it follows a parent set
	 * with `Transformable::setParent` just like the shapes' bounds do. Inherits the local box's
	 * advance-box semantics (see `getLocalBounds`).
	 *
	 * @return The text's world-space bounding box.
	 */
	FloatRect getGlobalBounds() const;

protected:
	/**
	 * @brief Submits this text's glyph quads to the render window.
	 *
	 * @param target Render window this shape is being drawn into.
	 * @param states Extra per-draw state; a caller-supplied `states.shader` overrides the font's SDF
	 * shader (and, since it isn't guaranteed to declare `u_OutlineColor`/`u_OutlineWidth`, the
	 * outline is not applied in that case -- honour the `RenderStates` contract in a custom shader
	 * meant to replace it).
	 */
	void draw(RenderWindow& target, const RenderStates& states) const override;

private:
	std::shared_ptr<SdfFont> font;
	std::u32string string;
	float characterSize;
	Color color;
	Color outlineColor;
	float outlineThickness;
};

} /* namespace gl2d */

#endif /* SDFTEXT_HPP_ */
